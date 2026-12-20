#include "tessera/net.hpp"

#include "helpers.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <catch2/catch_test_macros.hpp>

#include <stdexcept>
#include <thread>

using namespace tessera;
using namespace std::chrono;

TEST_CASE("endpoint parsing") {
    const auto m = net::parse_endpoint("mcast");
    REQUIRE(m);
    CHECK(m->to_string() == "mcast://239.2.3.1:6969");

    const auto t = net::parse_endpoint("tcp://tak.example.org");
    REQUIRE(t);
    CHECK(t->kind == net::Endpoint::Kind::tcp);
    CHECK(t->port == 8087);

    const auto s = net::parse_endpoint("tls://10.0.0.5:9000");
    REQUIRE(s);
    CHECK(s->kind == net::Endpoint::Kind::tls);
    CHECK(s->host == "10.0.0.5");
    CHECK(s->port == 9000);

    const auto v6 = net::parse_endpoint("tls://[::1]:9000");
    REQUIRE(v6);
    CHECK(v6->host == "::1");
    CHECK(v6->port == 9000);
    CHECK(v6->to_string() == "tls://[::1]:9000");
    const auto bare = net::parse_endpoint("tcp://fd00::5");
    REQUIRE(bare);
    CHECK(bare->host == "fd00::5");
    CHECK(bare->port == 8087);
    CHECK_FALSE(net::parse_endpoint("tcp://[::1"));
    CHECK_FALSE(net::parse_endpoint("tcp://[::1]x"));
    CHECK_FALSE(net::parse_endpoint("tcp://host:"));

    CHECK_FALSE(net::parse_endpoint("tcp://"));
    CHECK_FALSE(net::parse_endpoint("tcp://host:0"));
    CHECK_FALSE(net::parse_endpoint("tcp://host:70000"));
    CHECK_FALSE(net::parse_endpoint("http://host"));
    CHECK_FALSE(net::parse_endpoint("host:8087"));
}

TEST_CASE("framer splits a TAK Server stream into events") {
    net::StreamFramer f;
    const std::string a = R"(<?xml version="1.0"?><event uid="a"><point/></event>)";
    const std::string b = R"(<event uid="b"><detail><events/></detail></event>)";
    const std::string stream = "\n  " + a + "\n" + b;

    // Feed one byte at a time: the worst case for split reads.
    std::vector<std::string> out;
    for (const char c : stream) {
        f.feed({&c, 1});
        while (auto m = f.next()) out.push_back(*m);
    }
    REQUIRE(out.size() == 2);
    CHECK(out[0] == a);
    CHECK(out[1] == b);
    CHECK(f.buffered() == 0);
}

TEST_CASE("framer isn't fooled by </event> in CDATA or comments") {
    const std::string a = R"(<event uid="a"><detail><remarks><![CDATA[x</event>y]]></remarks><!-- </event> --></detail></event>)";
    const std::string b = R"(<event uid="b"/>)";  // self-closing
    const std::string c = R"(<event uid="c"><detail/></event>)";
    const std::string stream = a + b + "\n" + c;
    for (const std::size_t chunk : {std::size_t{1}, std::size_t{7}, stream.size()}) {
        INFO(chunk);
        net::StreamFramer f;
        std::vector<std::string> out;
        for (std::size_t i = 0; i < stream.size(); i += chunk) {
            f.feed(std::string_view(stream).substr(i, chunk));
            while (auto m = f.next()) out.push_back(*m);
        }
        REQUIRE(out.size() == 3);
        CHECK(out[0] == a);
        CHECK(out[1] == b);
        CHECK(out[2] == c);
    }
}

TEST_CASE("framer skips many oversized events without recursing") {
    net::StreamFramer f(32);
    std::string big;
    for (int i = 0; i < 20000; ++i) big += "<event uid='" + std::string(40, 'x') + "'></event>";
    f.feed(big + "<event></event>");
    CHECK(f.next() == "<event></event>");
}

TEST_CASE("framer drops an event that grows past the limit") {
    net::StreamFramer f(64);
    f.feed("<event uid='x'>" + std::string(200, 'y'));
    CHECK_FALSE(f.next());
    CHECK(f.buffered() == 0);
    f.feed("</event><event uid='ok'></event>");
    CHECK(f.next() == "<event uid='ok'></event>");
}

TEST_CASE("framer ignores <event in comments and CDATA outside a frame") {
    const std::string real = "<event uid='real'></event>";
    const std::string next = "<event uid='next'></event>";
    const std::string stream = "<!-- <event uid='fake'> -->" + real + "<![CDATA[<event uid='c'>]]>" +
                               "<?pi <event uid='p'> ?>" + next;
    for (const std::size_t chunk : {std::size_t{1}, std::size_t{5}, stream.size()}) {
        INFO(chunk);
        net::StreamFramer f;
        std::vector<std::string> out;
        for (std::size_t i = 0; i < stream.size(); i += chunk) {
            f.feed(std::string_view(stream).substr(i, chunk));
            while (auto m = f.next()) out.push_back(*m);
        }
        REQUIRE(out.size() == 2);
        CHECK(out[0] == real);
        CHECK(out[1] == next);
        CHECK(f.buffered() == 0);
    }
}

TEST_CASE("framer doesn't resync inside the CDATA of a dropped event") {
    const std::string next = "<event uid='next'></event>";
    const std::string stream = "<event uid='big'><remarks><![CDATA[" + std::string(100, 'x') +
                               "<event uid='inner'></event>]]></remarks><!-- <event uid='c'> --></event>" +
                               next;
    for (const std::size_t chunk : {std::size_t{1}, std::size_t{9}, std::size_t{100}}) {
        INFO(chunk);
        net::StreamFramer f(64);
        std::vector<std::string> out;
        for (std::size_t i = 0; i < stream.size(); i += chunk) {
            f.feed(std::string_view(stream).substr(i, chunk));
            while (auto m = f.next()) out.push_back(*m);
        }
        REQUIRE(out.size() == 1);
        CHECK(out[0] == next);
        CHECK(f.buffered() == 0);
    }
}

TEST_CASE("framer gives up on a dropped event that never closes") {
    net::StreamFramer f(64);
    f.feed("<event uid='x'><detail>");
    f.feed(std::string(1000, 'y'));
    CHECK_FALSE(f.next());
    f.feed("<event uid='ok'></event>");
    CHECK(f.next() == "<event uid='ok'></event>");
}

TEST_CASE("framer drops an oversized unterminated comment and its rest") {
    net::StreamFramer f(64);
    f.feed("<!-- " + std::string(100, 'z'));
    CHECK_FALSE(f.next());
    CHECK(f.buffered() < 64);
    f.feed("<event uid='hidden'></event> --><event uid='ok'></event>");
    CHECK(f.next() == "<event uid='ok'></event>");
}

TEST_CASE("framer ignores junk with no event in it") {
    net::StreamFramer f;
    f.feed(std::string(10000, 'z'));
    CHECK_FALSE(f.next());
    CHECK(f.buffered() == 0);
}

TEST_CASE("multicast loopback: send then receive") {
    net::Endpoint ep;
    ep.host = "239.2.3.99";  // not the real SA group, so we don't talk to devices nearby
    ep.port = 46969;
    std::unique_ptr<net::Connection> conn;
    try {
        conn = net::connect(ep);
    } catch (const std::runtime_error& e) {
        SKIP("no multicast on this host: " << e.what());
    }
    const auto xml = cot::to_xml(cot::make_position_report("loop-1", "LOOP", 1.5, 2.5));
    try {
        conn->send(xml);
    } catch (const std::runtime_error& e) {
        SKIP("can't send multicast on this host: " << e.what());
    }
    const auto got = conn->receive(2s);
    if (!got) SKIP("multicast loopback isn't routed on this host");
    CHECK(*got == xml);
}

TEST_CASE("tcp: receives events a server streams") {
    const int listener = ::socket(AF_INET, SOCK_STREAM, 0);
    REQUIRE(listener >= 0);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    REQUIRE(::bind(listener, reinterpret_cast<sockaddr*>(&addr), sizeof addr) == 0);
    socklen_t len = sizeof addr;
    REQUIRE(::getsockname(listener, reinterpret_cast<sockaddr*>(&addr), &len) == 0);
    REQUIRE(::listen(listener, 1) == 0);

    const auto one = cot::to_xml(cot::make_position_report("srv-1", "ONE", 1, 1));
    const auto two = cot::to_xml(cot::make_position_report("srv-2", "TWO", 2, 2));
    std::string echoed(256, '\0');
    std::thread server([&] {
        const int c = ::accept(listener, nullptr, nullptr);
        const std::string both = one + two;
        // Send in two uneven pieces so a message is split across reads.
        (void)::send(c, both.data(), 10, 0);
        std::this_thread::sleep_for(20ms);
        (void)::send(c, both.data() + 10, both.size() - 10, 0);
        const auto n = ::recv(c, echoed.data(), echoed.size(), MSG_WAITALL);
        echoed.resize(n > 0 ? static_cast<std::size_t>(n) : 0);
        ::close(c);
    });

    net::Endpoint ep{net::Endpoint::Kind::tcp, "127.0.0.1", ntohs(addr.sin_port)};
    {
        const auto conn = net::connect(ep);
        CHECK(conn->receive(2s) == one);
        CHECK(conn->receive(2s) == two);
        conn->send(std::string(256, 'k'));
        server.join();
        CHECK(echoed == std::string(256, 'k'));
        CHECK_THROWS_AS(conn->receive(1s), std::runtime_error);  // server closed
    }
    ::close(listener);
}
