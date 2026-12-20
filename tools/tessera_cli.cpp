// tessera: validate, send and listen for Cursor on Target messages.
#include "tessera/cot.hpp"
#include "tessera/net.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <charconv>
#include <cmath>
#include <format>
#include <limits>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <cerrno>
#include <poll.h>
#include <signal.h>
#include <unistd.h>

namespace {

using namespace std::chrono;
using tessera::cot::Severity;

constexpr const char* usage = R"(usage: tessera <command> [options]

commands:
  validate [FILE|-]     check a CoT XML file (or stdin) and list any issues
      --pretty            print the normalised message on success
  send                  send a position report, or a file with --file
      --lat DEG --lon DEG --callsign NAME
      --uid ID            default: a random tessera-XXXXXXXX id
      --type TYPE         default: a-f-G-U-C (friendly ground unit)
      --remarks TEXT
      --stale SECONDS     default: 60
      --file PATH         send this message instead of building one
      --stream            send each event read from stdin as it arrives,
                          all over one connection (as a device stays connected)
      --count N           send N times (default 1)
      --interval SECONDS  time between sends (default 5)
  listen                print incoming messages, one line each
      --count N           stop after N messages
      --raw               print the XML instead of a summary

connection options (send, listen):
  --to / --from ENDPOINT  mcast (default, 239.2.3.1:6969), mcast://GROUP:PORT,
                          tcp://HOST[:8087] or tls://HOST[:8089]
  --iface IP              multicast: local interface address
  --cert PEM --key PEM --ca PEM
                          tls: client certificate, key and server CA
  --key-password-file PATH
                          tls: read the key's password from the first line
                          of PATH, or set TESSERA_KEY_PASSWORD
  --key-password PW       tls: the key's password on the command line
                          (visible to other users in ps)
  --no-verify-hostname    tls: check the chain but not the server name
)";

volatile std::sig_atomic_t stop_requested = 0;

struct Args {
    std::string command;
    std::vector<std::string> positional;
    std::map<std::string, std::string> values;
    std::map<std::string, bool> flags;

    [[nodiscard]] std::optional<std::string> get(const std::string& k) const {
        const auto it = values.find(k);
        return it == values.end() ? std::nullopt : std::optional(it->second);
    }
    [[nodiscard]] bool has(const std::string& k) const { return flags.contains(k); }
};

struct UsageError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

bool contains(const std::vector<std::string>& list, const std::string& item) {
    return std::find(list.begin(), list.end(), item) != list.end();
}

const std::vector<std::string> connection_options = {"--iface", "--cert", "--key", "--ca", "--key-password",
                                                     "--key-password-file", "--no-verify-hostname"};

// The options each command takes, so a typo or a misplaced option is refused
// rather than ignored.
std::vector<std::string> options_for(const std::string& command) {
    std::vector<std::string> out = {"--help", "-h"};
    if (command == "validate") {
        out.push_back("--pretty");
    } else if (command == "send") {
        out.insert(out.end(), {"--lat", "--lon", "--callsign", "--uid", "--type", "--remarks", "--stale", "--file",
                               "--stream", "--count", "--interval", "--to"});
        out.insert(out.end(), connection_options.begin(), connection_options.end());
    } else if (command == "listen") {
        out.insert(out.end(), {"--count", "--raw", "--from"});
        out.insert(out.end(), connection_options.begin(), connection_options.end());
    }
    return out;
}

Args parse_args(int argc, char** argv) {
    static const std::vector<std::string> boolean = {"--pretty", "--raw", "--stream", "--no-verify-hostname", "--help", "-h"};
    static const std::vector<std::string> valued = {
        "--lat",   "--lon", "--callsign", "--uid",   "--type",  "--remarks", "--stale",        "--file",
        "--count", "--interval", "--to",  "--from",  "--iface", "--cert",    "--key",          "--ca",
        "--key-password", "--key-password-file"};
    Args a;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg.starts_with("-") && arg != "-") {
            if (contains(boolean, arg)) {
                a.flags[arg] = true;
            } else if (!contains(valued, arg)) {
                throw UsageError("unknown option " + arg);
            } else if (i + 1 < argc) {
                a.values[arg] = argv[++i];
            } else {
                throw UsageError(arg + " needs a value");
            }
        } else if (a.command.empty()) {
            a.command = arg;
        } else {
            a.positional.push_back(arg);
        }
    }
    if (a.command == "validate" || a.command == "send" || a.command == "listen") {
        const auto allowed = options_for(a.command);
        for (const auto& [k, v] : a.values) {
            if (!contains(allowed, k)) throw UsageError(a.command + " doesn't take " + k);
        }
        for (const auto& [k, v] : a.flags) {
            if (!contains(allowed, k)) throw UsageError(a.command + " doesn't take " + k);
        }
    }
    return a;
}

// From here on, Ctrl+C and SIGTERM set a flag that the caller's loop checks,
// so it can stop cleanly. Only commands whose waits are all short or polled
// install this; elsewhere the default action ends the program at once. No
// SA_RESTART, so a blocking call returns EINTR rather than carrying on.
void stop_on_signals() {
    struct sigaction sa {};
    sa.sa_handler = [](int) { stop_requested = 1; };
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);
}

// Waits for `d`, a little at a time, returning early once a stop is requested.
void sleep_unless_stopped(duration<double> d) {
    const auto deadline = steady_clock::now() + duration_cast<steady_clock::duration>(d);
    while (!stop_requested) {
        const auto left = deadline - steady_clock::now();
        if (left <= steady_clock::duration::zero()) return;
        std::this_thread::sleep_for(std::min<steady_clock::duration>(left, milliseconds(100)));
    }
}

double number(const Args& a, const std::string& key, std::optional<double> fallback = std::nullopt) {
    const auto v = a.get(key);
    if (!v) {
        if (fallback) return *fallback;
        throw UsageError(key + " is required");
    }
    double out = 0;
    const auto [ptr, ec] = std::from_chars(v->data(), v->data() + v->size(), out);
    if (ec != std::errc{} || ptr != v->data() + v->size() || !std::isfinite(out)) {
        throw UsageError(key + " must be a number");
    }
    return out;
}

long integer(const Args& a, const std::string& key, long fallback, long min, long max) {
    const auto v = a.get(key);
    if (!v) return fallback;
    long out = 0;
    const auto [ptr, ec] = std::from_chars(v->data(), v->data() + v->size(), out);
    if (ec != std::errc{} || ptr != v->data() + v->size() || out < min || out > max) {
        throw UsageError(std::format("{} must be a whole number from {} to {}", key, min, max));
    }
    return out;
}

// Text from the network goes to a terminal: replace control characters so a
// message can't move the cursor, retitle the window or forge extra lines.
// `keep_newlines` is for --raw, where the XML's own line breaks are wanted.
std::string printable(std::string_view text, bool keep_newlines = false) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto c = static_cast<unsigned char>(text[i]);
        if (keep_newlines && (c == '\n' || c == '\t')) {
            out += static_cast<char>(c);
        } else if (c < 0x20 || c == 0x7f) {
            out += '?';
        } else if (c == 0xc2 && i + 1 < text.size() && static_cast<unsigned char>(text[i + 1]) < 0xa0 &&
                   static_cast<unsigned char>(text[i + 1]) >= 0x80) {
            out += '?';  // a UTF-8 encoded C1 control (U+0080 to U+009F)
            ++i;
        } else {
            out += static_cast<char>(c);
        }
    }
    return out;
}

std::string read_input(const std::string& path) {
    if (path == "-") return {std::istreambuf_iterator<char>(std::cin), {}};
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("can't open " + path);
    return {std::istreambuf_iterator<char>(in), {}};
}

void print_issues(const std::vector<tessera::cot::Issue>& issues) {
    for (const auto& i : issues) {
        std::cerr << (i.severity == Severity::error ? "error  " : "warning") << "  " << printable(i.field) << ": "
                  << printable(i.message) << '\n';
    }
}

std::string random_uid() {
    std::random_device rd;
    std::uniform_int_distribution<unsigned> dist(0, 0xFFFF'FFFF);
    char buf[24];
    std::snprintf(buf, sizeof buf, "tessera-%08x", dist(rd));
    return buf;
}

tessera::net::Endpoint endpoint(const Args& a, const char* key) {
    const auto text = a.get(key).value_or("mcast");
    const auto ep = tessera::net::parse_endpoint(text);
    if (!ep) throw UsageError("can't read endpoint '" + text + "' (try mcast, tcp://host:8087 or tls://host:8089)");
    return *ep;
}

tessera::net::Options net_options(const Args& a) {
    tessera::net::Options o;
    o.interface_ip = a.get("--iface").value_or("");
    o.tls.cert_file = a.get("--cert").value_or("");
    o.tls.key_file = a.get("--key").value_or("");
    o.tls.ca_file = a.get("--ca").value_or("");
    // The password is best kept out of argv, where ps and shell history see it.
    const auto pw = a.get("--key-password");
    const auto pw_file = a.get("--key-password-file");
    if (pw && pw_file) throw UsageError("give --key-password or --key-password-file, not both");
    if (pw) {
        o.tls.key_password = *pw;
    } else if (pw_file) {
        std::ifstream in(*pw_file, std::ios::binary);
        if (!in) throw std::runtime_error("can't open " + *pw_file);
        // A directory opens fine on Linux but can't be read; say so rather than use an empty password.
        if (!std::getline(in, o.tls.key_password) && in.bad()) {
            throw std::runtime_error("can't read " + *pw_file);
        }
        if (o.tls.key_password.ends_with('\r')) o.tls.key_password.pop_back();
    } else if (const char* env = std::getenv("TESSERA_KEY_PASSWORD")) {
        o.tls.key_password = env;
    }
    o.tls.verify_hostname = !a.has("--no-verify-hostname");
    return o;
}

int cmd_validate(const Args& a) {
    const auto path = a.positional.empty() ? std::string("-") : a.positional.front();
    const auto result = tessera::cot::parse(read_input(path));
    print_issues(result.issues);
    if (!result.ok()) {
        std::cerr << path << ": invalid\n";
        return 1;
    }
    if (a.has("--pretty")) {
        std::cout << tessera::cot::to_xml(*result.event, true);
    } else {
        std::cout << path << ": ok\n";
    }
    return 0;
}

// A TAK Server sends a protocol message (type t-x-takp-v) once it has set up a
// new client, and drops reports from a client that sends and hangs up before
// that. So on a stream, wait briefly for it before sending, as ATAK does.
// Servers that don't send one (taky, openssl s_server) just cost the wait.
void await_server_hello(tessera::net::Connection& conn, const tessera::net::Endpoint& ep) {
    if (ep.kind == tessera::net::Endpoint::Kind::multicast) return;
    const auto msg = conn.receive(std::chrono::milliseconds{1500});
    if (!msg) return;
    const auto parsed = tessera::cot::parse(*msg);
    if (!parsed.event || parsed.event->type != "t-x-takp-v") return;
    std::string version = "a TAK Server";
    const auto at = msg->find("serverVersion=\"");
    if (at != std::string::npos) {
        const auto start = at + 15;
        const auto end = msg->find('"', start);
        if (end != std::string::npos) version = "TAK Server " + printable(msg->substr(start, end - start));
    }
    std::cerr << "connected to " << version << '\n';
}

// Reads CoT events from stdin as they arrive and sends each valid one over a
// single connection. A TAK Server drops reports from a client that hangs up
// right after sending, so a simulated device should stay connected like this.
int cmd_send_stream(const Args& a) {
    const auto ep = endpoint(a, "--to");
    const auto conn = tessera::net::connect(ep, net_options(a));
    await_server_hello(*conn, ep);
    stop_on_signals();
    const bool stream = ep.kind != tessera::net::Endpoint::Kind::multicast;
    tessera::net::StreamFramer framer;
    long skipped = 0;
    std::array<char, 8192> buf{};
    while (!stop_requested) {
        // Wait for stdin a little at a time, so Ctrl+C is seen while idle.
        pollfd in{STDIN_FILENO, POLLIN, 0};
        const int ready = ::poll(&in, 1, 200);
        if (ready < 0 && errno == EINTR) continue;
        if (ready < 0) throw std::runtime_error("can't wait for stdin");
        // A TAK Server relays other clients' reports to us. Read and drop
        // them, so the server's sends never back up, and a server that hung
        // up is noticed now rather than at the next send.
        while (stream && conn->receive(std::chrono::milliseconds{0})) {
        }
        if (ready == 0) continue;
        const auto n = ::read(STDIN_FILENO, buf.data(), buf.size());
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) throw std::runtime_error("can't read stdin");
        if (n == 0) break;
        framer.feed({buf.data(), static_cast<std::size_t>(n)});
        while (auto msg = framer.next()) {
            const auto result = tessera::cot::parse(*msg);
            print_issues(result.issues);
            if (!result.ok()) {
                ++skipped;
                std::cerr << "skipped an invalid message\n";
                continue;
            }
            const auto xml = tessera::cot::to_xml(*result.event);
            conn->send(xml);
            std::cerr << "sent " << xml.size() << " bytes to " << ep.to_string() << '\n';
        }
    }
    if (!stop_requested && framer.buffered() > 0) {
        ++skipped;
        std::cerr << "skipped an incomplete message at the end of the input\n";
    }
    return skipped == 0 ? 0 : 1;
}

int cmd_send(const Args& a) {
    if (a.has("--stream")) return cmd_send_stream(a);
    const auto count = integer(a, "--count", 1, 1, 1'000'000);
    const auto interval_s = number(a, "--interval", 5);
    if (interval_s < 0 || interval_s > 86400) throw UsageError("--interval must be from 0 to 86400 seconds");
    const auto interval = duration<double>(interval_s);
    const auto ep = endpoint(a, "--to");

    std::optional<std::string> fixed;
    if (const auto file = a.get("--file")) {
        const auto result = tessera::cot::parse(read_input(*file));
        print_issues(result.issues);
        if (!result.ok()) throw std::runtime_error(*file + " is not a valid CoT message; not sending it");
        fixed = tessera::cot::to_xml(*result.event);
    }

    // Read every option before connecting, so a typo fails fast.
    tessera::cot::Event base;
    if (!fixed) {
        base = tessera::cot::make_position_report(a.get("--uid").value_or(random_uid()),
                                                  a.get("--callsign").value_or("TESSERA"),
                                                  number(a, "--lat"), number(a, "--lon"));
        if (const auto t = a.get("--type")) base.type = *t;
        if (const auto r = a.get("--remarks")) base.detail.remarks = *r;
    }
    const auto stale = seconds(integer(a, "--stale", 60, 1, 365L * 24 * 3600));
    if (!fixed) {
        auto sample = base;
        sample.stale = sample.start + stale;
        const auto issues = tessera::cot::validate(sample);
        print_issues(issues);
        const bool bad = std::any_of(issues.begin(), issues.end(),
                                     [](const auto& i) { return i.severity == Severity::error; });
        if (bad) throw std::runtime_error("the message would be invalid; not sending it");
    }

    const auto conn = tessera::net::connect(ep, net_options(a));
    await_server_hello(*conn, ep);
    stop_on_signals();
    for (long i = 0; i < count && !stop_requested; ++i) {
        std::string xml;
        if (fixed) {
            xml = *fixed;
        } else {
            auto event = base;  // fresh timestamps on every send
            event.time = event.start = tessera::cot::now();
            event.stale = event.start + stale;
            xml = tessera::cot::to_xml(event);
        }
        conn->send(xml);
        std::cerr << "sent " << xml.size() << " bytes to " << ep.to_string() << '\n';
        if (i + 1 < count) sleep_unless_stopped(interval);
    }
    return 0;
}

std::string summary(const tessera::cot::ParseResult& r) {
    const auto& e = *r.event;
    const auto callsign = e.detail.contact && e.detail.contact->callsign ? printable(*e.detail.contact->callsign) : std::string("-");
    char pos[64];
    std::snprintf(pos, sizeof pos, "%.5f,%.5f", e.point.lat, e.point.lon);
    std::ostringstream out;
    out << tessera::cot::format_time(e.time).substr(11, 8) << "Z  " << printable(e.type) << "  " << callsign << "  " << pos
        << "  " << printable(e.uid);
    if (e.stale < tessera::cot::now()) out << "  [stale]";
    if (e.detail.remarks && !e.detail.remarks->text.empty()) {
        out << "  \"" << printable(e.detail.remarks->text) << '"';
    }
    if (!r.ok()) out << "  [invalid]";
    return out.str();
}

int cmd_listen(const Args& a) {
    const auto limit = integer(a, "--count", 0, 0, std::numeric_limits<long>::max());
    const auto ep = endpoint(a, "--from");
    const auto conn = tessera::net::connect(ep, net_options(a));
    stop_on_signals();
    std::cerr << "listening on " << ep.to_string() << " (Ctrl+C to stop)\n";

    long seen = 0;
    while (!stop_requested && (limit == 0 || seen < limit)) {
        const auto msg = conn->receive(milliseconds(250));
        if (!msg) continue;
        ++seen;
        if (a.has("--raw")) {
            std::cout << printable(*msg, true) << '\n' << std::flush;
            continue;
        }
        const auto result = tessera::cot::parse(*msg);
        if (!result.event) {
            std::cout << "unreadable message (" << msg->size() << " bytes)\n" << std::flush;
            print_issues(result.issues);
            continue;
        }
        std::cout << summary(result) << '\n' << std::flush;
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    std::signal(SIGPIPE, SIG_IGN);  // a closed connection becomes an error, not a crash
    try {
        const auto args = parse_args(argc, argv);
        if (args.command.empty() || args.has("--help") || args.has("-h") || args.command == "help") {
            std::cout << usage;
            return args.command.empty() && !args.has("--help") && !args.has("-h") ? 2 : 0;
        }
        if (args.command == "validate") return cmd_validate(args);
        if (args.command == "send") return cmd_send(args);
        if (args.command == "listen") return cmd_listen(args);
        throw UsageError("unknown command '" + args.command + "'");
    } catch (const UsageError& e) {
        std::cerr << "tessera: " << e.what() << "\n\n" << usage;
        return 2;
    } catch (const std::exception& e) {
        std::cerr << "tessera: " << e.what() << '\n';
        return 1;
    }
}
