#include "tessera/net.hpp"

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <charconv>
#include <cstring>
#include <format>
#include <stdexcept>
#include <system_error>
#include <utility>

#if TESSERA_HAS_TLS
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#endif

namespace tessera::net {
namespace {

using namespace std::chrono;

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

// Waits until fd is readable. False on timeout.
bool wait_readable(int fd, milliseconds timeout) {
    pollfd p{fd, POLLIN, 0};
    while (true) {
        const int n = ::poll(&p, 1, static_cast<int>(timeout.count()));
        if (n > 0) return true;
        if (n == 0) return false;
        if (errno != EINTR) fail("poll");
    }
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
        if (!wait_readable(sock_.get(), timeout)) return std::nullopt;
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

    int last_errno = 0;
    for (auto* ai = found; ai != nullptr; ai = ai->ai_next) {
        Socket s(::socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol));
        if (s.get() < 0) continue;
#ifdef SO_NOSIGPIPE
        set_option(s.get(), SOL_SOCKET, SO_NOSIGPIPE, 1, "SO_NOSIGPIPE");
#endif
        if (::connect(s.get(), ai->ai_addr, ai->ai_addrlen) == 0) return s;
        last_errno = errno;
    }
    errno = last_errno;
    fail(std::format("can't connect to {}:{}", ep.host, ep.port));
}

#ifdef MSG_NOSIGNAL
constexpr int send_flags = MSG_NOSIGNAL;
#else
constexpr int send_flags = 0;
#endif

class Tcp final : public Connection {
public:
    explicit Tcp(const Endpoint& ep) : sock_(tcp_connect(ep)) {}

    void send(std::string_view message) override {
        while (!message.empty()) {
            const auto n = ::send(sock_.get(), message.data(), message.size(), send_flags);
            if (n < 0) {
                if (errno == EINTR) continue;
                fail("send");
            }
            message.remove_prefix(static_cast<std::size_t>(n));
        }
    }

    std::optional<std::string> receive(milliseconds timeout) override {
        const auto deadline = steady_clock::now() + timeout;
        while (true) {
            if (auto msg = framer_.next()) return msg;
            const auto left = duration_cast<milliseconds>(deadline - steady_clock::now());
            if (left.count() <= 0 || !wait_readable(sock_.get(), left)) return std::nullopt;
            std::array<char, 8192> buf{};
            const auto n = ::recv(sock_.get(), buf.data(), buf.size(), 0);
            if (n < 0) {
                if (errno == EINTR) continue;
                fail("recv");
            }
            if (n == 0) throw std::runtime_error("connection closed by server");
            framer_.feed({buf.data(), static_cast<std::size_t>(n)});
        }
    }

private:
    Socket sock_;
    StreamFramer framer_;
};

#if TESSERA_HAS_TLS

std::string openssl_error(const std::string& what) {
    const unsigned long code = ERR_get_error();
    std::array<char, 256> buf{};
    if (code != 0) ERR_error_string_n(code, buf.data(), buf.size());
    ERR_clear_error();
    return std::format("{}: {}", what, code != 0 ? buf.data() : "unknown TLS error");
}

int password_callback(char* buf, int size, int /*rwflag*/, void* userdata) {
    const auto* pw = static_cast<const std::string*>(userdata);
    const auto n = std::min(static_cast<std::size_t>(size), pw->size());
    std::memcpy(buf, pw->data(), n);
    return static_cast<int>(n);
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

        in_addr probe{};
        const bool is_ip = ::inet_pton(AF_INET, ep.host.c_str(), &probe) == 1;
        if (!is_ip) SSL_set_tlsext_host_name(ssl, ep.host.c_str());
        if (opt.verify_hostname) {
            const int ok = is_ip ? X509_VERIFY_PARAM_set1_ip_asc(SSL_get0_param(ssl), ep.host.c_str())
                                 : SSL_set1_host(ssl, ep.host.c_str());
            if (ok != 1) throw std::runtime_error(openssl_error("can't set expected host name"));
        }

        if (SSL_connect(ssl) != 1) {
            const long verify = SSL_get_verify_result(ssl);
            if (verify != X509_V_OK) {
                throw std::runtime_error(std::format("TLS handshake with {}:{} failed: {}", ep.host, ep.port,
                                                     X509_verify_cert_error_string(verify)));
            }
            throw std::runtime_error(openssl_error(std::format("TLS handshake with {}:{} failed", ep.host, ep.port)));
        }
    }

    void send(std::string_view message) override {
        while (!message.empty()) {
            std::size_t written = 0;
            if (SSL_write_ex(ssl_.get(), message.data(), message.size(), &written) != 1) {
                throw std::runtime_error(openssl_error("TLS write failed"));
            }
            message.remove_prefix(written);
        }
    }

    std::optional<std::string> receive(milliseconds timeout) override {
        const auto deadline = steady_clock::now() + timeout;
        while (true) {
            if (auto msg = framer_.next()) return msg;
            // Data may already be decrypted and waiting inside OpenSSL.
            if (SSL_pending(ssl_.get()) == 0) {
                const auto left = duration_cast<milliseconds>(deadline - steady_clock::now());
                if (left.count() <= 0 || !wait_readable(sock_.get(), left)) return std::nullopt;
            }
            std::array<char, 8192> buf{};
            std::size_t n = 0;
            if (SSL_read_ex(ssl_.get(), buf.data(), buf.size(), &n) != 1) {
                const int err = SSL_get_error(ssl_.get(), 0);
                if (err == SSL_ERROR_WANT_READ || err == SSL_ERROR_WANT_WRITE) continue;
                if (err == SSL_ERROR_ZERO_RETURN) throw std::runtime_error("connection closed by server");
                throw std::runtime_error(openssl_error("TLS read failed"));
            }
            framer_.feed({buf.data(), n});
        }
    }

private:
    std::string password_;
    std::unique_ptr<SSL_CTX, decltype(&SSL_CTX_free)> ctx_;
    Socket sock_;
    std::unique_ptr<SSL, decltype(&SSL_free)> ssl_;  // declared after sock_: freed first
    StreamFramer framer_;
};

#endif  // TESSERA_HAS_TLS

bool starts_tag(std::string_view buf, std::size_t pos, std::string_view tag) {
    if (buf.compare(pos, tag.size(), tag) != 0) return false;
    const auto after = pos + tag.size();
    if (after >= buf.size()) return true;  // can't tell yet; treat as a match
    const char c = buf[after];
    return c == ' ' || c == '>' || c == '/' || c == '\t' || c == '\r' || c == '\n';
}

}  // namespace

std::string Endpoint::to_string() const {
    const char* scheme = kind == Kind::multicast ? "mcast" : kind == Kind::tcp ? "tcp" : "tls";
    return std::format("{}://{}:{}", scheme, host, port);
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
    if (const auto colon = rest.rfind(':'); colon != std::string_view::npos) {
        const auto port_text = rest.substr(colon + 1);
        unsigned value = 0;
        const auto [ptr, ec] = std::from_chars(port_text.data(), port_text.data() + port_text.size(), value);
        if (ec != std::errc{} || ptr != port_text.data() + port_text.size() || value == 0 || value > 65535) {
            return std::nullopt;
        }
        ep.port = static_cast<std::uint16_t>(value);
        rest = rest.substr(0, colon);
    }
    if (rest.empty()) return std::nullopt;
    ep.host = std::string(rest);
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

std::optional<std::string> StreamFramer::next() {
    // Find the start of the next event, ignoring anything before it
    // (keep-alive whitespace, stray bytes).
    std::size_t start = std::string::npos;
    for (auto pos = buf_.find("<event"); pos != std::string::npos; pos = buf_.find("<event", pos + 1)) {
        if (starts_tag(buf_, pos, "<event")) {
            start = pos;
            break;
        }
    }
    if (start == std::string::npos) {
        // Nothing to return yet. Keep a declaration that may belong to the
        // next event, or a "<" that may be the start of "<event", and drop
        // the rest.
        auto keep = buf_.rfind("<?xml");
        if (keep == std::string::npos) keep = buf_.rfind('<');
        if (keep == std::string::npos || buf_.size() - keep > max_) keep = buf_.size();
        buf_.erase(0, keep);
        return std::nullopt;
    }
    // Keep an XML declaration that directly precedes the event.
    std::size_t begin = start;
    if (const auto decl = buf_.rfind("<?xml", start); decl != std::string::npos) {
        const auto decl_end = buf_.find("?>", decl);
        if (decl_end != std::string::npos && buf_.find_first_not_of(" \t\r\n", decl_end + 2) == start) begin = decl;
    }

    const auto close = buf_.find("</event>", start);
    if (close == std::string::npos) {
        // An event that never ends would otherwise grow the buffer forever.
        if (buf_.size() - begin > max_) buf_.clear();
        return std::nullopt;
    }
    const auto end = close + std::string_view("</event>").size();
    if (end - begin > max_) {
        buf_.erase(0, end);
        return next();
    }
    std::string message = buf_.substr(begin, end - begin);
    buf_.erase(0, end);
    return message;
}

}  // namespace tessera::net
