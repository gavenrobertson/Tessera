// Sending and receiving CoT over UDP multicast and TAK Server streams.
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace tessera::net {

struct Endpoint {
    enum class Kind { multicast, tcp, tls };
    Kind kind = Kind::multicast;
    std::string host = "239.2.3.1";  // ATAK situational awareness mesh
    std::uint16_t port = 6969;

    [[nodiscard]] std::string to_string() const;
};

// Accepts "mcast", "mcast://239.2.3.1:6969", "tcp://host:8087" or
// "tls://host:8089". The port may be left out for the usual TAK default.
[[nodiscard]] std::optional<Endpoint> parse_endpoint(std::string_view text);

struct TlsOptions {
    std::string cert_file;     // client certificate, PEM
    std::string key_file;      // client private key, PEM
    std::string key_password;  // TAK Server's default is "atakatak"
    std::string ca_file;       // trust store for the server's certificate, PEM
    bool verify_hostname = true;
};

struct Options {
    std::string interface_ip;  // multicast only: local IPv4 to send and join on
    TlsOptions tls;
};

// A message connection. Multicast carries one event per datagram; TCP and
// TLS carry a stream of back-to-back <event> documents.
class Connection {
public:
    virtual ~Connection() = default;
    virtual void send(std::string_view message) = 0;
    // Returns the next complete message, or nothing if the timeout passes.
    // Throws std::runtime_error when a stream is closed or fails.
    virtual std::optional<std::string> receive(std::chrono::milliseconds timeout) = 0;
};

// Throws std::runtime_error if the connection can't be set up.
[[nodiscard]] std::unique_ptr<Connection> connect(const Endpoint& endpoint,
                                                  const Options& options = {});

[[nodiscard]] bool tls_available();

// Splits a TCP byte stream into individual <event> documents. TAK Server
// sends XML CoT with no length prefix, so the end tag is the frame boundary.
class StreamFramer {
public:
    explicit StreamFramer(std::size_t max_message = 1 << 20) : max_(max_message) {}
    void feed(std::string_view bytes);
    [[nodiscard]] std::optional<std::string> next();
    [[nodiscard]] std::size_t buffered() const { return buf_.size(); }

private:
    bool skip_dropped();

    std::string buf_;
    std::size_t max_;
    // Set while the rest of an oversized event (or comment, CDATA, PI) that
    // was dropped is still arriving, so text inside it can't start a frame.
    bool dropping_ = false;
    int drop_depth_ = 0;          // <event> nesting inside the dropped part
    std::string drop_close_;      // end marker of the comment/CDATA/PI we're in
    std::size_t drop_skipped_ = 0;  // bytes thrown away since the drop began
};

}  // namespace tessera::net
