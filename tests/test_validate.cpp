#include "helpers.hpp"

#include <catch2/catch_test_macros.hpp>

#include <limits>

using namespace tessera::cot;
using namespace std::chrono;

namespace {
Event good() {
    return make_position_report("u-1", "ALPHA", 34.73, -86.58, 60s, TimePoint{sys_days{2026y / December / 15}});
}
}  // namespace

TEST_CASE("a fresh position report is valid") { CHECK(validate(good()).empty()); }

TEST_CASE("the broken fixture reports each problem") {
    const auto r = parse(read_fixture("broken.xml"));
    CHECK_FALSE(r.ok());
    CHECK(has_issue(r.issues, "uid", Severity::error));
    CHECK(has_issue(r.issues, "type", Severity::error));
    CHECK(has_issue(r.issues, "lat", Severity::error));
    CHECK(has_issue(r.issues, "ce", Severity::error));
    CHECK(has_issue(r.issues, "stale", Severity::error));
}

TEST_CASE("type grammar") {
    CHECK(is_valid_type("a-f-G-U-C"));
    CHECK(is_valid_type("b-t-f"));
    CHECK(is_valid_type("t-x-c-t"));
    CHECK_FALSE(is_valid_type(""));
    CHECK_FALSE(is_valid_type("a--G"));
    CHECK_FALSE(is_valid_type("a-f-G-"));
    CHECK_FALSE(is_valid_type("a f G"));
}

TEST_CASE("atoms with an unknown affiliation or dimension are warnings") {
    auto e = good();
    e.type = "a-z-G";
    CHECK(has_issue(validate(e), "type", Severity::warning));
    e.type = "a-f-Q";
    CHECK(has_issue(validate(e), "type", Severity::warning));
    e.type = "a-h-A-M-F-Q";  // hostile fixed-wing aircraft
    CHECK(validate(e).empty());
}

TEST_CASE("coordinates and errors are range-checked") {
    auto e = good();
    e.point.lat = -90.0001;
    CHECK(has_issue(validate(e), "lat", Severity::error));
    e = good();
    e.point.lon = 180.5;
    CHECK(has_issue(validate(e), "lon", Severity::error));
    e = good();
    e.point.le = -3;
    CHECK(has_issue(validate(e), "le", Severity::error));
}

TEST_CASE("time ordering") {
    auto e = good();
    e.stale = e.start;
    CHECK(has_issue(validate(e), "stale", Severity::error));
    e = good();
    e.start = e.time - 1s;
    CHECK(has_issue(validate(e), "start", Severity::warning));
}

TEST_CASE("detail sanity checks are warnings") {
    auto e = good();
    e.detail.contact->callsign = "";
    e.detail.track = Track{400.0, -1.0, {}};
    const auto issues = validate(e);
    CHECK(has_issue(issues, "callsign", Severity::warning));
    CHECK(has_issue(issues, "course", Severity::warning));
    CHECK(has_issue(issues, "speed", Severity::warning));
}

TEST_CASE("an absent callsign is a warning and unset course and speed are not checked") {
    auto e = good();
    e.detail.contact->callsign.reset();
    e.detail.track = Track{};
    const auto issues = validate(e);
    CHECK(has_issue(issues, "callsign", Severity::warning));
    CHECK_FALSE(has_issue(issues, "course", Severity::warning));
    CHECK_FALSE(has_issue(issues, "speed", Severity::warning));
}

TEST_CASE("control characters XML forbids are errors") {
    auto e = make_position_report("u\x01", "a\x02", 1, 2, 60s, TimePoint{sys_days{2026y / December / 15}});
    e.other.push_back({"access", "x\x03"});
    const auto issues = validate(e);
    CHECK(has_issue(issues, "uid", Severity::error));
    CHECK(has_issue(issues, "callsign", Severity::error));
    CHECK(has_issue(issues, "access", Severity::error));
    CHECK(validate(good()).empty());
}

TEST_CASE("times outside years 0000..9999 are errors") {
    auto e = good();
    e.stale = TimePoint{sys_days{year{10000} / January / 1}};
    CHECK(has_issue(validate(e), "stale", Severity::error));
}

TEST_CASE("malformed extra fragments are errors") {
    for (const auto* raw : {"<a><b>", R"(<link uid="x"/><oops)", R"(<__group name="Red" role="HQ"/></detail><x>)",
                            "text", R"(<a x="1" x="2"/>)", "text<a/>", "<a/>tail"}) {
        INFO(raw);
        auto e = good();
        e.detail.extra = {raw};
        CHECK(has_issue(validate(e), "extra", Severity::error));
        e = good();
        e.extra = {raw};
        CHECK(has_issue(validate(e), "extra", Severity::error));
    }
    auto e = good();
    e.detail.extra = {R"(<takv os="34"/>)", R"(<a/><b/>)"};
    CHECK(validate(e).empty());
}

TEST_CASE("extra attributes that can't be written are errors") {
    auto e = good();
    e.other = {{"uid", "dup"}};
    CHECK(has_issue(validate(e), "uid", Severity::error));
    e = good();
    e.point.other = {{"a b", "1"}};
    CHECK(has_issue(validate(e), "other", Severity::error));
    e = good();
    e.other = {{"access", "x"}, {"access", "y"}};
    CHECK(has_issue(validate(e), "access", Severity::error));
    e = good();
    e.other = {{"access", "Undefined"}, {"qos", "1-r-c"}};
    e.point.other = {{"ex:tra", "1"}};
    CHECK(validate(e).empty());
}

TEST_CASE("numbers to_xml can't write back are errors") {
    const double inf = std::numeric_limits<double>::infinity();
    auto e = good();
    e.point.ce = inf;
    e.point.le = inf;
    e.detail.track = Track{inf, std::numeric_limits<double>::quiet_NaN(), {}};
    const auto issues = validate(e);
    for (const auto* field : {"ce", "le", "course", "speed"}) {
        INFO(field);
        CHECK(has_issue(issues, field, Severity::error));
    }
    CHECK(!parse(to_xml(e)).ok());  // why validate must reject it
}
