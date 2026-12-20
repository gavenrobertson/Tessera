#include "helpers.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace tessera::cot;

TEST_CASE("reads a real ATAK position report") {
    const auto r = parse(read_fixture("atak_position.xml"));
    REQUIRE(r.ok());
    CHECK(r.issues.empty());
    const auto& e = *r.event;
    CHECK(e.uid == "ANDROID-589520ccfcd20f01");
    CHECK(e.type == "a-f-G-U-C");
    CHECK(e.how == "h-e");
    CHECK(format_time(e.stale) == "2026-12-15T18:36:00.000Z");
    CHECK(e.point.lat == 34.7304);
    CHECK(e.point.lon == -86.5861);
    CHECK(e.point.hae == 190.4);
    CHECK(e.point.le == unknown);

    REQUIRE(e.detail.contact);
    CHECK(e.detail.contact->callsign == "RAVEN-2");
    CHECK(e.detail.contact->endpoint == "192.168.1.24:4242:tcp");
    REQUIRE(e.detail.group);
    CHECK(e.detail.group->name == "Cyan");
    CHECK(e.detail.group->role == "Team Lead");
    REQUIRE(e.detail.track);
    CHECK(e.detail.track->course == 271.5);
    // takv, uid, precisionlocation and status are kept as they were.
    REQUIRE(e.detail.extra.size() == 4);
    CHECK(e.detail.extra[0].starts_with("<takv "));
}

TEST_CASE("keeps remarks and unknown elements") {
    const auto r = parse(read_fixture("hostile_marker.xml"));
    REQUIRE(r.ok());
    CHECK(r.event->detail.remarks->text == "Two vehicles, heading west on the access road.");
    REQUIRE(r.event->detail.extra.size() == 1);
    CHECK(r.event->detail.extra[0].find("relation=\"p-p\"") != std::string::npos);
}

TEST_CASE("reports malformed XML without throwing") {
    const auto r = parse("<event uid='x'><point lat='1'");
    CHECK_FALSE(r.ok());
    CHECK_FALSE(r.event);
    CHECK(has_issue(r.issues, "xml", Severity::error));
}

TEST_CASE("rejects documents that aren't events") {
    const auto r = parse("<message>hi</message>");
    CHECK_FALSE(r.event);
    CHECK(has_issue(r.issues, "xml", Severity::error));
    CHECK(parse("").issues.size() == 1);
}

TEST_CASE("lists every missing required attribute") {
    const auto r = parse(R"(<event version="2.0"><point lat="1" lon="2"/></event>)");
    REQUIRE(r.event);
    CHECK_FALSE(r.ok());
    for (const auto* field : {"uid", "type", "how", "time", "start", "stale"}) {
        CHECK(has_issue(r.issues, field, Severity::error));
    }
    // ...and doesn't repeat the same field twice.
    CHECK(std::count_if(r.issues.begin(), r.issues.end(), [](auto& i) { return i.field == "uid"; }) == 1);
}

TEST_CASE("warns, not fails, on missing hae/ce/le") {
    const auto r = parse(R"(<event version="2.0" uid="u" type="a-f-G" how="m-g"
        time="2026-12-15T18:30:00Z" start="2026-12-15T18:30:00Z" stale="2026-12-15T18:31:00Z">
        <point lat="1" lon="2"/></event>)");
    CHECK(r.ok());
    CHECK(has_issue(r.issues, "hae", Severity::warning));
    CHECK(r.event->point.ce == unknown);
}

TEST_CASE("bad numbers are errors, including nan and inf") {
    for (const auto* lat : {"north", "nan", "inf", "1e999", ""}) {
        const auto xml = std::string(R"(<event version="2.0" uid="u" type="a-f-G" how="m-g")") +
                         R"( time="2026-12-15T18:30:00Z" start="2026-12-15T18:30:00Z" stale="2026-12-15T18:31:00Z">)" +
                         R"(<point lat=")" + lat + R"(" lon="2" hae="0" ce="0" le="0"/></event>)";
        const auto r = parse(xml);
        INFO(lat);
        CHECK(has_issue(r.issues, "lat", Severity::error));
    }
}

TEST_CASE("does not expand entities from a DOCTYPE") {
    const auto r = parse(R"(<?xml version="1.0"?>
<!DOCTYPE event [<!ENTITY x "expanded">]>
<event version="2.0" uid="&x;" type="a-f-G" how="m-g" time="2026-12-15T18:30:00Z"
 start="2026-12-15T18:30:00Z" stale="2026-12-15T18:31:00Z"><point lat="1" lon="2" hae="0" ce="0" le="0"/></event>)");
    REQUIRE(r.event);
    CHECK(r.event->uid != "expanded");
}

TEST_CASE("keeps attributes of modelled elements") {
    const auto pos = parse(read_fixture("atak_position.xml"));
    REQUIRE(pos.ok());
    REQUIRE(pos.event->detail.contact->other.size() == 1);
    CHECK(pos.event->detail.contact->other[0] == Attribute{"phone", "+1-256-555-0142"});

    const auto marker = parse(read_fixture("hostile_marker.xml"));
    REQUIRE(marker.ok());
    REQUIRE(marker.event->detail.remarks->other.size() == 2);
    CHECK(marker.event->detail.remarks->other[0].name == "source");
}

namespace {
const std::string valid_event =
    R"(<event version="2.0" uid="u" type="a-f-G" how="m-g" time="2026-12-15T18:30:00Z")"
    R"( start="2026-12-15T18:30:00Z" stale="2026-12-15T18:31:00Z"><point lat="1" lon="2" hae="0" ce="0" le="0"/>)";
}  // namespace

TEST_CASE("rejects a second root element") {
    const auto r = parse(valid_event + "</event><event uid='evil'/>");
    CHECK_FALSE(r.ok());
    CHECK(has_issue(r.issues, "xml", Severity::error));
}

TEST_CASE("rejects repeated attributes") {
    const auto r = parse(R"(<event uid="u1" uid="u2"/>)");
    CHECK_FALSE(r.ok());
    CHECK(r.issues.at(0).message.find("a repeated 'uid' attribute on <event>") != std::string::npos);
}

TEST_CASE("rejects control characters XML forbids") {
    CHECK_FALSE(parse(valid_event + "<detail><remarks>&#27;]0;pwned&#7;</remarks></detail></event>").ok());
    CHECK_FALSE(parse(valid_event + "<detail><contact callsign='a&#1;b'/></detail></event>").ok());
    CHECK(parse(valid_event + "<detail><remarks>line one&#10;line two&#9;tabbed</remarks></detail></event>").ok());
}

TEST_CASE("keeps event and point attributes, a second detail and other event children") {
    const auto r = parse(R"(<event version="2.0" uid="u" type="a-f-G" how="m-g" access="Undefined" qos="1-r-c")"
                         R"( time="2026-12-15T18:30:00Z" start="2026-12-15T18:30:00Z" stale="2026-12-15T18:31:00Z">)"
                         R"(<point lat="1" lon="2" hae="0" ce="1" le="1" extra="x"/>)"
                         R"(<detail><contact callsign="A"/></detail><detail><remarks>hi</remarks></detail>)"
                         R"(<signature v="1"/></event>)");
    REQUIRE(r.ok());
    const auto& e = *r.event;
    CHECK(e.other == std::vector<Attribute>{{"access", "Undefined"}, {"qos", "1-r-c"}});
    CHECK(e.point.other == std::vector<Attribute>{{"extra", "x"}});
    CHECK(e.detail.contact->callsign == "A");
    REQUIRE(e.extra.size() == 2);
    CHECK(e.extra[0] == "<detail><remarks>hi</remarks></detail>");
    CHECK(e.extra[1] == R"(<signature v="1"/>)");

    const auto xml = to_xml(e);
    CHECK(xml.find(R"(access="Undefined" qos="1-r-c")") != std::string::npos);
    CHECK(xml.find(R"(le="1" extra="x"/>)") != std::string::npos);
    CHECK(xml.find("<detail><remarks>hi</remarks></detail>") != std::string::npos);
    const auto again = parse(xml);
    REQUIRE(again.ok());
    CHECK(*again.event == e);
}

TEST_CASE("warns when markup nested in a modelled element is dropped") {
    const auto r = parse(valid_event + "<detail><remarks>a<b>bold</b></remarks></detail></event>");
    CHECK(r.ok());
    CHECK(has_issue(r.issues, "remarks", Severity::warning));
}

TEST_CASE("a sign after a leading plus is not a number") {
    const auto r = parse(R"(<event version="2.0" uid="u" type="a-f-G" how="m-g" time="2026-12-15T18:30:00Z")"
                         R"( start="2026-12-15T18:30:00Z" stale="2026-12-15T18:31:00Z">)"
                         R"(<point lat="+-5" lon="+2" hae="0" ce="0" le="0"/></event>)");
    CHECK_FALSE(r.ok());
    CHECK(has_issue(r.issues, "lat", Severity::error));
    CHECK_FALSE(has_issue(r.issues, "lon", Severity::error));
}

TEST_CASE("an empty first detail and attributes on detail survive a round trip") {
    const std::string head = R"(<event version="2.0" uid="u" type="a-f-G" how="m-g" time="2026-12-15T18:30:00Z")"
                             R"( start="2026-12-15T18:30:00Z" stale="2026-12-15T18:31:00Z">)";
    for (const std::string body : {R"(<point lat="1" lon="2" hae="0" ce="1" le="1"/><detail/><detail><foo/></detail>)",
                                   R"(<detail/><x/><point lat="1" lon="2" hae="0" ce="1" le="1"/><detail><y/></detail>)",
                                   R"(<point lat="1" lon="2" hae="0" ce="1" le="1"/><detail a="1"><foo/></detail>)"}) {
        INFO(body);
        const auto r = parse(head + body + "</event>");
        REQUIRE(r.ok());
        const auto again = parse(to_xml(*r.event));
        REQUIRE(again.ok());
        CHECK(*again.event == *r.event);
    }
    const auto r = parse(head + R"(<point lat="1" lon="2" hae="0" ce="1" le="1"/><detail a="1"/></event>)");
    REQUIRE(r.ok());
    CHECK(r.event->detail.other == std::vector<Attribute>{{"a", "1"}});
    CHECK(to_xml(*r.event).find(R"(<detail a="1"/>)") != std::string::npos);
}
