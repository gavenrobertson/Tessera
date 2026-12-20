#include "helpers.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace tessera::cot;
using namespace std::chrono;

TEST_CASE("fixtures survive parse, write, parse unchanged") {
    for (const auto* name : {"atak_position.xml", "hostile_marker.xml"}) {
        INFO(name);
        const auto first = parse(read_fixture(name));
        REQUIRE(first.ok());
        for (const bool pretty : {false, true}) {
            const auto second = parse(to_xml(*first.event, pretty));
            REQUIRE(second.ok());
            CHECK(*second.event == *first.event);
        }
    }
}

TEST_CASE("writes a compact, single-line message") {
    const auto e = make_position_report("u-1", "ALPHA", 34.73, -86.58, 60s,
                                        TimePoint{sys_days{2026y / December / 15} + 18h});
    const auto xml = to_xml(e);
    CHECK(xml.find('\n') == std::string::npos);
    CHECK(xml.starts_with(R"(<?xml version="1.0" encoding="UTF-8" standalone="yes"?><event version="2.0" uid="u-1")"));
    CHECK(xml.find(R"(stale="2026-12-15T18:01:00.000Z")") != std::string::npos);
    CHECK(xml.find(R"(<point lat="34.73" lon="-86.58" hae="9999999" ce="9999999" le="9999999"/>)") != std::string::npos);
    CHECK(xml.find(R"(<contact callsign="ALPHA"/>)") != std::string::npos);
}

TEST_CASE("escapes text so a callsign can't inject markup") {
    auto e = make_position_report("u-1", R"(A"/><evil x=")", 0, 0);
    e.detail.remarks = "<b>& more</b>";
    const auto back = parse(to_xml(e));
    REQUIRE(back.ok());
    CHECK(back.event->detail.contact->callsign == R"(A"/><evil x=")");
    CHECK(back.event->detail.remarks->text == "<b>& more</b>");
    CHECK(back.event->detail.extra.empty());
}

TEST_CASE("an event with no detail writes no <detail>") {
    auto e = make_position_report("u-1", "x", 0, 0);
    e.detail = {};
    CHECK(to_xml(e).find("<detail") == std::string::npos);
}

TEST_CASE("doesn't invent group attributes that weren't there") {
    auto e = make_position_report("u-1", "x", 0, 0);
    e.detail.group = Group{"Cyan", "", {}};
    const auto xml = to_xml(e);
    CHECK(xml.find(R"(<__group name="Cyan"/>)") != std::string::npos);
}

TEST_CASE("doesn't invent track or contact attributes that weren't there") {
    const auto r = parse(R"(<event version="2.0" uid="u" type="a-f-G" how="m-g" time="2026-12-15T18:30:00Z")"
                         R"( start="2026-12-15T18:30:00Z" stale="2026-12-15T18:31:00Z">)"
                         R"(<point lat="1" lon="2" hae="0" ce="0" le="0"/>)"
                         R"(<detail><track speed="3"/><contact endpoint="*:-1:stcp"/></detail></event>)");
    REQUIRE(r.ok());
    CHECK_FALSE(r.event->detail.track->course);
    CHECK_FALSE(r.event->detail.contact->callsign);
    const auto xml = to_xml(*r.event);
    CHECK(xml.find(R"(<contact endpoint="*:-1:stcp"/>)") != std::string::npos);
    CHECK(xml.find(R"(<track speed="3"/>)") != std::string::npos);
}

TEST_CASE("leaves out a malformed extra fragment entirely") {
    for (const auto* raw : {"<a><b>", R"(<link uid="x"/><oops)", R"(<__group name="Red" role="HQ"/></detail><x>)"}) {
        INFO(raw);
        auto e = make_position_report("u-1", "x", 0, 0);
        e.detail.extra = {raw, R"(<takv os="34"/>)"};
        e.extra = {raw};
        const auto xml = to_xml(e);
        CHECK(xml.find("<a") == std::string::npos);
        CHECK(xml.find("<link") == std::string::npos);
        CHECK(xml.find("<oops") == std::string::npos);
        CHECK(xml.find("<__group") == std::string::npos);
        CHECK(xml.find(R"(<takv os="34"/>)") != std::string::npos);
        const auto back = parse(xml);
        REQUIRE(back.ok());
        CHECK_FALSE(back.event->detail.group);
    }
}

TEST_CASE("an offset time at the end of year 9999 doesn't relay as an unreadable time") {
    const auto r = parse(R"(<event version="2.0" uid="u" type="a-f-G" how="m-g" time="2026-12-15T18:30:00Z")"
                         R"( start="2026-12-15T18:30:00Z" stale="9999-12-31T23:59:59-01:00">)"
                         R"(<point lat="1" lon="2" hae="0" ce="0" le="0"/></event>)");
    CHECK_FALSE(r.ok());
    CHECK(has_issue(r.issues, "stale", Severity::error));
}

TEST_CASE("an event whose XML would not parse fails validation") {
    auto e = make_position_report("u\x01", "a", 0, 0);
    CHECK_FALSE(validate(e).empty());
    CHECK_FALSE(parse(to_xml(e)).ok());
}
