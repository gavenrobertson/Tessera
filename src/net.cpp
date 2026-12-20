#include "tessera/net.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <pthread.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <climits>
#include <csignal>
#include <cstring>
#include <format>
#include <stdexcept>
#include <utility>

#if TESSERA_HAS_TLS
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#endif

namespace tessera::net {
namespace {

using namespace std::chrono;

constexpr auto connect_timeout = seconds{10};
constexpr auto send_timeout = seconds{30};

[[noreturn]] void fail(const std::string& what) {
    throw std::runtime_error(std::format("{}: {}", what, std::strerror(errno)));
}

class Socket {
public:
    explicit Socket(int fd = -1) : fd_(fd) {}
    Socket(Socket&& o) noexcept : fd_(std::exchange(o.fd_, -1)) {}
    Socket& operator=(Socket&& o) noexcept {
        if (this != &o) {
            reset();
            fd_ = std::exchange(o.fd_, -1);
        }
        return *this;
    }
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    ~Socket() { reset(); }
    [[nodiscard]] int get() const { return fd_; }

private:
    void reset() {
        if (fd_ >= 0) ::close(fd_);
        fd_ = -1;
    }
    int fd_;
};

milliseconds left_until(steady_clock::time_point deadline) {
    return std::max(milliseconds{0}, duration_cast<milliseconds>(deadline - steady_clock::now()));
}

// Waits for `events` on fd until the deadline. False on timeout.
bool wait_for(int fd, short events, steady_clock::time_point deadline) {
    while (true) {
        pollfd p{fd, events, 0};
        const auto left = std::min<long long>(left_until(deadline).count(), INT_MAX);
        const int n = ::poll(&p, 1, static_cast<int>(left));
        if (n > 0) return true;
        if (n == 0) return false;
        if (errno != EINTR) fail("poll");
    }
}

void set_nonblocking(int fd) {
    const int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags < 0 || ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) fail("fcntl");
}

in_addr ipv4(const std::string& text, const char* what) {
    in_addr a{};
    if (::inet_pton(AF_INET, text.c_str(), &a) != 1) {
        throw std::runtime_error(std::format("{} '{}' is not an IPv4 address", what, text));
    }
    return a;
}

template <typename T>
void set_option(int fd, int level, int name, const T& value, const char* what) {
    if (::setsockopt(fd, level, name, &value, sizeof(value)) != 0) fail(what);
}

class Multicast final : public Connection {
public:
    Multicast(const Endpoint& ep, const Options& opt) : sock_(::socket(AF_INET, SOCK_DGRAM, 0)) {
        const int fd = sock_.get();
        if (fd < 0) fail("socket");

        const in_addr group = ipv4(ep.host, "multicast group");
        if ((ntohl(group.s_addr) >> 28) != 0xE) {
            throw std::runtime_error(std::format("{} is not a multicast address (224.0.0.0/4)", ep.host));
        }
        const in_addr iface = opt.interface_ip.empty() ? in_addr{htonl(INADDR_ANY)}
                                                       : ipv4(opt.interface_ip, "interface");

        // Several programs on one machine (ATAK, WinTAK, this tool) can all
        // listen on the same port.
        set_option(fd, SOL_SOCKET, SO_REUSEADDR, 1, "SO_REUSEADDR");
#ifdef SO_REUSEPORT
        set_option(fd, SOL_SOCKET, SO_REUSEPORT, 1, "SO_REUSEPORT");
#endif
        sockaddr_in local{};
        local.sin_family = AF_INET;
        local.sin_port = htons(ep.port);
        local.sin_addr.s_addr = htonl(INADDR_ANY);
        if (::bind(fd, reinterpret_cast<sockaddr*>(&local), sizeof(local)) != 0) fail("bind");
#ifdef IP_MULTICAST_ALL
        // Linux otherwise delivers every group joined on this port by any
        // socket on the host, not just the one this socket joins.
        set_option(fd, IPPROTO_IP, IP_MULTICAST_ALL, 0, "IP_MULTICAST_ALL");
#endif

        ip_mreq join{};
        join.imr_multiaddr = group;
        join.imr_interface = iface;
        set_option(fd, IPPROTO_IP, IP_ADD_MEMBERSHIP, join, "join multicast group");
        if (!opt.interface_ip.empty()) set_option(fd, IPPROTO_IP, IP_MULTICAST_IF, iface, "IP_MULTICAST_IF");
        set_option(fd, IPPROTO_IP, IP_MULTICAST_TTL, static_cast<unsigned char>(1), "IP_MULTICAST_TTL");
        set_option(fd, IPPROTO_IP, IP_MULTICAST_LOOP, static_cast<unsigned char>(1), "IP_MULTICAST_LOOP");

        dest_.sin_family = AF_INET;
        dest_.sin_port = htons(ep.port);
        dest_.sin_addr = group;
    }

    void send(std::string_view message) override {
        const auto n = ::sendto(sock_.get(), message.data(), message.size(), 0,
                                reinterpret_cast<const sockaddr*>(&dest_), sizeof(dest_));
        if (n < 0) fail("sendto");
    }

    std::optional<std::string> receive(milliseconds timeout) override {
        if (!wait_for(sock_.get(), POLLIN, steady_clock::now() + timeout)) return std::nullopt;
        std::string buf(65536, '\0');
        const auto n = ::recv(sock_.get(), buf.data(), buf.size(), 0);
        if (n < 0) fail("recv");
        buf.resize(static_cast<std::size_t>(n));
        return buf;
    }

private:
    Socket sock_;
    sockaddr_in dest_{};
};

// Connects with a deadline and returns a non-blocking socket, so no later
// read or write can stall past the timeout its caller asked for.
Socket tcp_connect(const Endpoint& ep) {
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* found = nullptr;
    const auto port = std::to_string(ep.port);
    if (const int rc = ::getaddrinfo(ep.host.c_str(), port.c_str(), &hints, &found); rc != 0) {
        throw std::runtime_error(std::format("can't resolve {}: {}", ep.host, ::gai_strerror(rc)));
    }
    std::unique_ptr<addrinfo, decltype(&::freeaddrinfo)> list(found, &::freeaddrinfo);

    // Each address gets an equal share of what's left of the timeout, so one
    // that silently drops SYNs (a broken IPv6 path, say) can't use it all up.
    const auto deadline = steady_clock::now() + connect_timeout;
    int last_errno = ETIMEDOUT;
    int remaining = 0;
    for (auto* ai = found; ai != nullptr; ai = ai->ai_next) ++remaining;
    for (auto* ai = found; ai != nullptr; ai = ai->ai_next, --remaining) {
        Socket s(::socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol));
        if (s.get() < 0) continue;
#ifdef SO_NOSIGPIPE
        set_option(s.get(), SOL_SOCKET, SO_NOSIGPIPE, 1, "SO_NOSIGPIPE");
#endif
        set_nonblocking(s.get());
        if (::connect(s.get(), ai->ai_addr, ai->ai_addrlen) == 0) return s;
        if (errno != EINPROGRESS) {
            last_errno = errno;
            continue;
        }
        const auto attempt_deadline = steady_clock::now() + left_until(deadline) / remaining;
        if (!wait_for(s.get(), POLLOUT, attempt_deadline)) {
            last_errno = ETIMEDOUT;
            continue;
        }
        int err = 0;
        socklen_t len = sizeof err;
        if (::getsockopt(s.get(), SOL_SOCKET, SO_ERROR, &err, &len) == 0 && err == 0) return s;
        last_errno = err;
    }
    errno = last_errno;
    fail(std::format("can't connect to {}:{}", ep.host, ep.port));
}

#ifdef MSG_NOSIGNAL
constexpr int send_flags = MSG_NOSIGNAL;
#else
constexpr int send_flags = 0;  // SO_NOSIGPIPE is set on the socket instead
#endif

class Tcp final : public Connection {
public:
    explicit Tcp(const Endpoint& ep) : sock_(tcp_connect(ep)) {}

    void send(std::string_view message) override {
        const auto deadline = steady_clock::now() + send_timeout;
        while (!message.empty()) {
            const auto n = ::send(sock_.get(), message.data(), message.size(), send_flags);
            if (n >= 0) {
                message.remove_prefix(static_cast<std::size_t>(n));
            } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
                if (!wait_for(sock_.get(), POLLOUT, deadline)) throw std::runtime_error("send timed out");
            } else if (errno != EINTR) {
                fail("send");
            }
        }
    }

    std::optional<std::string> receive(milliseconds timeout) override {
        const auto deadline = steady_clock::now() + timeout;
        while (true) {
            if (auto msg = framer_.next()) return msg;
            std::array<char, 8192> buf{};
            const auto n = ::recv(sock_.get(), buf.data(), buf.size(), 0);
            if (n > 0) {
                framer_.feed({buf.data(), static_cast<std::size_t>(n)});
            } else if (n == 0) {
                throw std::runtime_error("connection closed by server");
            } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
                if (!wait_for(sock_.get(), POLLIN, deadline)) return std::nullopt;
            } else if (errno != EINTR) {
                fail("recv");
            }
        }
    }

private:
    Socket sock_;
    StreamFramer framer_;
};

#if TESSERA_HAS_TLS

// OpenSSL writes to the socket without MSG_NOSIGNAL, so a peer that hangs up
// would raise SIGPIPE and kill the process. macOS has SO_NOSIGPIPE on the
// socket; elsewhere, block the signal for the duration of the call and
// swallow any SIGPIPE it raised.
class SigpipeGuard {
#ifndef SO_NOSIGPIPE
public:
    SigpipeGuard() {
        sigemptyset(&pipe_);
        sigaddset(&pipe_, SIGPIPE);
        sigset_t pending;
        sigpending(&pending);
        was_pending_ = sigismember(&pending, SIGPIPE) == 1;
        pthread_sigmask(SIG_BLOCK, &pipe_, &old_);
    }
    ~SigpipeGuard() {
        if (!was_pending_) {
            sigset_t pending;
            sigpending(&pending);
            if (sigismember(&pending, SIGPIPE) == 1) {
                const timespec zero{0, 0};
                while (sigtimedwait(&pipe_, nullptr, &zero) == -1 && errno == EINTR) {
                }
            }
        }
        pthread_sigmask(SIG_SETMASK, &old_, nullptr);
    }
    SigpipeGuard(const SigpipeGuard&) = delete;
    SigpipeGuard& operator=(const SigpipeGuard&) = delete;

private:
    sigset_t pipe_{};
    sigset_t old_{};
    bool was_pending_ = false;
#endif
};

std::string openssl_error(const std::string& what) {
    const int saved_errno = errno;
    const unsigned long code = ERR_get_error();
    std::array<char, 256> buf{};
    if (code != 0) ERR_error_string_n(code, buf.data(), buf.size());
    ERR_clear_error();
    if (code != 0) return std::format("{}: {}", what, buf.data());
    // No OpenSSL error queued: the socket itself failed (e.g. peer hung up).
    return std::format("{}: {}", what, saved_errno != 0 ? std::strerror(saved_errno) : "connection closed");
}

int password_callback(char* buf, int size, int /*rwflag*/, void* userdata) {
    const auto* pw = static_cast<const std::string*>(userdata);
    const auto n = std::min(static_cast<std::size_t>(size), pw->size());
    std::memcpy(buf, pw->data(), n);
    return static_cast<int>(n);
}

bool is_ip_literal(const std::string& host) {
    std::array<unsigned char, 16> buf{};
    return ::inet_pton(AF_INET, host.c_str(), buf.data()) == 1 ||
           ::inet_pton(AF_INET6, host.c_str(), buf.data()) == 1;
}

class Tls final : public Connection {
public:
    Tls(const Endpoint& ep, const TlsOptions& opt)
        : password_(opt.key_password), ctx_(SSL_CTX_new(TLS_client_method()), &SSL_CTX_free),
          ssl_(nullptr, &SSL_free) {
        if (!ctx_) throw std::runtime_error(openssl_error("SSL_CTX_new"));
        SSL_CTX* ctx = ctx_.get();
        SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION);

        const bool loaded = opt.ca_file.empty()
                                ? SSL_CTX_set_default_verify_paths(ctx) == 1
                                : SSL_CTX_load_verify_locations(ctx, opt.ca_file.c_str(), nullptr) == 1;
        if (!loaded) throw std::runtime_error(openssl_error("can't load CA file '" + opt.ca_file + "'"));
        SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, nullptr);

        if (!opt.cert_file.empty()) {
            SSL_CTX_set_default_passwd_cb(ctx, &password_callback);
            SSL_CTX_set_default_passwd_cb_userdata(ctx, &password_);
            const auto& key = opt.key_file.empty() ? opt.cert_file : opt.key_file;
            if (SSL_CTX_use_certificate_chain_file(ctx, opt.cert_file.c_str()) != 1) {
                throw std::runtime_error(openssl_error("can't load client certificate '" + opt.cert_file + "'"));
            }
            if (SSL_CTX_use_PrivateKey_file(ctx, key.c_str(), SSL_FILETYPE_PEM) != 1 ||
                SSL_CTX_check_private_key(ctx) != 1) {
                throw std::runtime_error(openssl_error("can't load private key '" + key + "'"));
            }
        }

        sock_ = tcp_connect(ep);
        ssl_.reset(SSL_new(ctx));
        if (!ssl_) throw std::runtime_error(openssl_error("SSL_new"));
        SSL* ssl = ssl_.get();
        SSL_set_fd(ssl, sock_.get());

        const bool is_ip = is_ip_literal(ep.host);
        if (!is_ip) SSL_set_tlsext_host_name(ssl, ep.host.c_str());
        if (opt.verify_hostname) {
            const int ok = is_ip ? X509_VERIFY_PARAM_set1_ip_asc(SSL_get0_param(ssl), ep.host.c_str())
                                 : SSL_set1_host(ssl, ep.host.c_str());
            if (ok != 1) throw std::runtime_error(openssl_error("can't set expected host name"));
        }

        const auto deadline = steady_clock::now() + connect_timeout;
        while (true) {
            const SigpipeGuard guard;
            const int rc = SSL_connect(ssl);
            if (rc == 1) break;
            const auto waited = wait_after(rc, deadline);
            if (waited == Wait::timed_out) {
                ERR_clear_error();
                throw std::runtime_error(std::format("TLS handshake with {}:{} timed out after {} s", ep.host,
                                                     ep.port, connect_timeout.count()));
            }
            if (waited == Wait::failed) {
                const long verify = SSL_get_verify_result(ssl);
                if (verify != X509_V_OK) {
                    throw std::runtime_error(std::format("TLS handshake with {}:{} failed: {}", ep.host,
                                                         ep.port, X509_verify_cert_error_string(verify)));
                }
                throw std::runtime_error(
                    openssl_error(std::format("TLS handshake with {}:{} failed", ep.host, ep.port)));
            }
        }
        healthy_ = true;
    }

    // Says goodbye with a TLS close_notify, as servers expect, without
    // waiting for the reply. OpenSSL forbids this after a fatal error.
    ~Tls() override {
        if (!healthy_) return;
        try {
            const SigpipeGuard guard;
            const auto deadline = steady_clock::now() + milliseconds{500};
            int rc = 0;
            while ((rc = SSL_shutdown(ssl_.get())) < 0 &&
                   SSL_get_error(ssl_.get(), rc) == SSL_ERROR_WANT_WRITE &&
                   wait_for(sock_.get(), POLLOUT, deadline)) {
            }
        } catch (...) {
            // A goodbye that can't be sent isn't worth more than closing the socket.
        }
        ERR_clear_error();  // leave the thread's queue empty for the caller's next connection
    }

    void send(std::string_view message) override {
        const auto deadline = steady_clock::now() + send_timeout;
        while (!message.empty()) {
            const SigpipeGuard guard;
            std::size_t written = 0;
            const int rc = SSL_write_ex(ssl_.get(), message.data(), message.size(), &written);
            if (rc == 1) {
                message.remove_prefix(written);
            } else if (const auto waited = wait_after(rc, deadline); waited != Wait::ready) {
                healthy_ = false;
                if (waited == Wait::timed_out) throw std::runtime_error("TLS write timed out");
                throw std::runtime_error(openssl_error("TLS write failed"));
            }
        }
    }

    std::optional<std::string> receive(milliseconds timeout) override {
        const auto deadline = steady_clock::now() + timeout;
        while (true) {
            if (auto msg = framer_.next()) return msg;
            const SigpipeGuard guard;
            std::array<char, 8192> buf{};
            std::size_t n = 0;
            const int rc = SSL_read_ex(ssl_.get(), buf.data(), buf.size(), &n);
            if (rc == 1) {
                framer_.feed({buf.data(), n});
                continue;
            }
            const int err = SSL_get_error(ssl_.get(), rc);
            if (err == SSL_ERROR_ZERO_RETURN) throw std::runtime_error("connection closed by server");
            if (err != SSL_ERROR_WANT_READ && err != SSL_ERROR_WANT_WRITE) {
                healthy_ = false;
                throw std::runtime_error(openssl_error("TLS read failed"));
            }
            if (wait_after(rc, deadline) != Wait::ready) return std::nullopt;
        }
    }

private:
    // After a non-blocking SSL call that didn't finish, waits until it can
    // make progress. A timeout is told apart from a real error so the caller
    // doesn't report a stale errno (EAGAIN) as the cause.
    enum class Wait { ready, timed_out, failed };
    Wait wait_after(int rc, steady_clock::time_point deadline) {
        short events = 0;
        switch (SSL_get_error(ssl_.get(), rc)) {
            case SSL_ERROR_WANT_READ:
                events = POLLIN;
                break;
            case SSL_ERROR_WANT_WRITE:
                events = POLLOUT;
                break;
            default:
                return Wait::failed;
        }
        return wait_for(sock_.get(), events, deadline) ? Wait::ready : Wait::timed_out;
    }

    std::string password_;
    std::unique_ptr<SSL_CTX, decltype(&SSL_CTX_free)> ctx_;
    Socket sock_;
    std::unique_ptr<SSL, decltype(&SSL_free)> ssl_;  // declared after sock_: freed first
    StreamFramer framer_;
    bool healthy_ = false;  // handshake done and no fatal error since
};

#endif  // TESSERA_HAS_TLS

// Whether buf at pos starts with pattern: yes, no, or "can't tell yet"
// because the buffer ends partway through it.
enum class Match { yes, no, incomplete };

Match match_at(std::string_view buf, std::size_t pos, std::string_view pattern) {
    const auto avail = buf.size() - pos;
    if (avail < pattern.size()) {
        return pattern.starts_with(buf.substr(pos)) ? Match::incomplete : Match::no;
    }
    return buf.compare(pos, pattern.size(), pattern) == 0 ? Match::yes : Match::no;
}

// Like match_at, but the name must end there: "<event" matches "<event "
// and "<event>", not "<events>".
Match match_tag(std::string_view buf, std::size_t pos, std::string_view tag) {
    const auto m = match_at(buf, pos, tag);
    if (m != Match::yes) return m;
    const auto after = pos + tag.size();
    if (after == buf.size()) return Match::incomplete;
    const char c = buf[after];
    const bool ends = c == ' ' || c == '>' || c == '/' || c == '\t' || c == '\r' || c == '\n';
    return ends ? Match::yes : Match::no;
}

// Index of the '>' that closes the tag starting at pos, skipping quoted
// attribute values. npos if the buffer ends first.
std::size_t tag_end(std::string_view buf, std::size_t pos) {
    char quote = 0;
    for (auto i = pos + 1; i < buf.size(); ++i) {
        const char c = buf[i];
        if (quote != 0) {
            if (c == quote) quote = 0;
        } else if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '>') {
            return i;
        }
    }
    return std::string_view::npos;
}

// Markup whose text is never a tag: CDATA, comments, processing instructions.
constexpr std::array<std::pair<std::string_view, std::string_view>, 3> sections{
    {{"<![CDATA[", "]]>"}, {"<!--", "-->"}, {"<?", "?>"}}};

// Where the next "<event" start tag outside comments, CDATA and PIs is.
// `incomplete` means the buffer ends inside a construct starting at `pos`
// that may hide or be one, so everything from `pos` on has to be kept.
struct Start {
    Match match;
    std::size_t pos;
};

Start find_start(std::string_view buf) {
    constexpr auto npos = std::string_view::npos;
    std::size_t i = 0;
    while ((i = buf.find('<', i)) != npos) {
        bool skipped = false;
        for (const auto& [open, close] : sections) {
            const auto m = match_at(buf, i, open);
            if (m == Match::incomplete) return {Match::incomplete, i};
            if (m == Match::yes) {
                const auto e = buf.find(close, i + open.size());
                if (e == npos) return {Match::incomplete, i};
                i = e + close.size();
                skipped = true;
                break;
            }
        }
        if (skipped) continue;
        const auto m = match_tag(buf, i, "<event");
        if (m != Match::no) return {m, i};
        ++i;
    }
    return {Match::no, npos};
}

// One past the end of the event that starts at `start`, or npos if it isn't
// all here yet. Skips comments, CDATA and processing instructions, so a
// "</event>" inside remarks text doesn't end the frame early.
std::size_t event_end(std::string_view buf, std::size_t start) {
    constexpr auto npos = std::string_view::npos;
    int depth = 0;
    std::size_t i = start;
    while ((i = buf.find('<', i)) != npos) {
        for (const auto& [open, close] : sections) {
            const auto m = match_at(buf, i, open);
            if (m == Match::incomplete) return npos;
            if (m == Match::yes) {
                const auto e = buf.find(close, i + open.size());
                if (e == npos) return npos;
                i = e + close.size();
                goto next_tag;
            }
        }
        {
            const auto close = match_tag(buf, i, "</event");
            const auto open = match_tag(buf, i, "<event");
            if (close == Match::incomplete || open == Match::incomplete) return npos;
            const auto e = tag_end(buf, i);
            if (e == npos) return npos;
            if (close == Match::yes) {
                if (--depth == 0) return e + 1;
            } else if (open == Match::yes && buf[e - 1] != '/') {
                ++depth;
            } else if (open == Match::yes && depth == 0) {
                return e + 1;  // a self-closing <event .../>
            }
            i = e + 1;
        }
    next_tag:;
    }
    return npos;
}

}  // namespace

std::string Endpoint::to_string() const {
    const char* scheme = kind == Kind::multicast ? "mcast" : kind == Kind::tcp ? "tcp" : "tls";
    const bool v6 = host.find(':') != std::string::npos;
    return std::format("{}://{}{}{}:{}", scheme, v6 ? "[" : "", host, v6 ? "]" : "", port);
}

std::optional<Endpoint> parse_endpoint(std::string_view text) {
    if (text == "mcast" || text == "multicast") return Endpoint{};

    Endpoint ep;
    const auto sep = text.find("://");
    if (sep == std::string_view::npos) return std::nullopt;
    const auto scheme = text.substr(0, sep);
    if (scheme == "mcast" || scheme == "udp") {
        ep.kind = Endpoint::Kind::multicast;
        ep.port = 6969;
    } else if (scheme == "tcp") {
        ep.kind = Endpoint::Kind::tcp;
        ep.port = 8087;
    } else if (scheme == "tls" || scheme == "ssl") {
        ep.kind = Endpoint::Kind::tls;
        ep.port = 8089;
    } else {
        return std::nullopt;
    }

    auto rest = text.substr(sep + 3);
    std::string_view host;
    std::string_view port_text;
    if (rest.starts_with('[')) {  // [IPv6]:port
        const auto close = rest.find(']');
        if (close == std::string_view::npos) return std::nullopt;
        host = rest.substr(1, close - 1);
        const auto after = rest.substr(close + 1);
        if (!after.empty()) {
            if (after.front() != ':') return std::nullopt;
            port_text = after.substr(1);
            if (port_text.empty()) return std::nullopt;
        }
    } else if (std::count(rest.begin(), rest.end(), ':') > 1) {
        host = rest;  // a bare IPv6 address; brackets are needed to add a port
    } else if (const auto colon = rest.find(':'); colon != std::string_view::npos) {
        host = rest.substr(0, colon);
        port_text = rest.substr(colon + 1);
        if (port_text.empty()) return std::nullopt;
    } else {
        host = rest;
    }

    if (!port_text.empty()) {
        unsigned value = 0;
        const auto [ptr, ec] = std::from_chars(port_text.data(), port_text.data() + port_text.size(), value);
        if (ec != std::errc{} || ptr != port_text.data() + port_text.size() || value == 0 || value > 65535) {
            return std::nullopt;
        }
        ep.port = static_cast<std::uint16_t>(value);
    }
    if (host.empty()) return std::nullopt;
    ep.host = std::string(host);
    return ep;
}

bool tls_available() { return TESSERA_HAS_TLS != 0; }

std::unique_ptr<Connection> connect(const Endpoint& ep, const Options& opt) {
    switch (ep.kind) {
        case Endpoint::Kind::multicast:
            return std::make_unique<Multicast>(ep, opt);
        case Endpoint::Kind::tcp:
            return std::make_unique<Tcp>(ep);
        case Endpoint::Kind::tls:
#if TESSERA_HAS_TLS
            return std::make_unique<Tls>(ep, opt.tls);
#else
            throw std::runtime_error("this build has no TLS support (configure with OpenSSL installed)");
#endif
    }
    throw std::logic_error("unknown endpoint kind");
}

void StreamFramer::feed(std::string_view bytes) { buf_.append(bytes); }

// Throws away the rest of a dropped event, or of a dropped comment, CDATA
// or PI, as it arrives, tracking the same structure event_end does so that
// "<event" text inside it isn't taken for a new frame. True once it's over.
bool StreamFramer::skip_dropped() {
    constexpr auto npos = std::string::npos;
    // Walk with a read offset and erase the consumed prefix once on the way
    // out: erasing per tag would move the rest of a large buffer every step.
    std::size_t pos = 0;
    const auto consume_to = [&](std::size_t to) {
        drop_skipped_ += to - pos;
        pos = to;
    };
    const auto done = [&](bool result) {
        buf_.erase(0, pos);
        return result;
    };
    while (true) {
        // A stream that never closes the dropped part would otherwise be
        // ignored forever: past this, give up and look for the next event.
        // Saturating, so a caller passing a huge max_message can't wrap the limit.
        if (drop_skipped_ / 8 >= max_) return done(true);
        if (!drop_close_.empty()) {
            const auto e = buf_.find(drop_close_, pos);
            if (e == npos) {
                // Keep a tail that may be the start of the end marker.
                consume_to(std::max(pos, buf_.size() - std::min(buf_.size(), drop_close_.size() - 1)));
                return done(false);
            }
            consume_to(e + drop_close_.size());
            drop_close_.clear();
            if (drop_depth_ == 0) return done(true);
            continue;
        }
        const auto i = buf_.find('<', pos);
        if (i == npos) {
            consume_to(buf_.size());
            return done(false);
        }
        consume_to(i);
        bool section = false;
        for (const auto& [open, close] : sections) {
            const auto m = match_at(buf_, pos, open);
            if (m == Match::incomplete) return done(false);
            if (m == Match::yes) {
                drop_close_ = close;
                consume_to(pos + open.size());
                section = true;
                break;
            }
        }
        if (section) continue;
        const auto close = match_tag(buf_, pos, "</event");
        const auto open = match_tag(buf_, pos, "<event");
        if (close == Match::incomplete || open == Match::incomplete) return done(false);
        const auto e = tag_end(buf_, pos);
        if (e == npos) {
            if (buf_.size() - pos <= max_) return done(false);
            buf_.clear();  // a tag that never ends: give up on this one too
            return true;
        }
        if (close == Match::yes) {
            --drop_depth_;
        } else if (open == Match::yes && buf_[e - 1] != '/') {
            ++drop_depth_;
        }
        consume_to(e + 1);
        if (drop_depth_ <= 0) return done(true);
    }
}

std::optional<std::string> StreamFramer::next() {
    while (true) {
        if (dropping_) {
            if (!skip_dropped()) return std::nullopt;
            dropping_ = false;
        }

        // Find the start of the next event, ignoring anything before it
        // (keep-alive whitespace, stray bytes, comments).
        const auto [found, start] = find_start(buf_);
        if (found == Match::no) {
            // Keep a declaration that may belong to the next event and drop
            // the rest.
            auto keep = buf_.rfind("<?xml");
            if (keep == std::string::npos || buf_.size() - keep > max_) keep = buf_.size();
            buf_.erase(0, keep);
            return std::nullopt;
        }

        // Keep an XML declaration that directly precedes the event.
        std::size_t begin = start;
        if (const auto decl = buf_.rfind("<?xml", start); decl != std::string::npos) {
            const auto decl_end = buf_.find("?>", decl);
            if (decl_end != std::string::npos && buf_.find_first_not_of(" \t\r\n", decl_end + 2) == start) {
                begin = decl;
            }
        }

        const auto end = found == Match::yes ? event_end(buf_, start) : std::string::npos;
        if (end == std::string::npos) {
            buf_.erase(0, begin);
            // An event (or comment) that never ends would otherwise grow the
            // buffer forever. Drop it, and the rest of it as it arrives.
            if (buf_.size() > max_) {
                buf_.erase(0, start - begin);
                dropping_ = true;
                drop_depth_ = 0;
                drop_close_.clear();
                drop_skipped_ = 0;
                continue;
            }
            return std::nullopt;
        }
        if (end - begin > max_) {  // complete but too big: skip it
            buf_.erase(0, end);
            continue;
        }
        std::string message = buf_.substr(begin, end - begin);
        buf_.erase(0, end);
        return message;
    }
}

}  // namespace tessera::net
