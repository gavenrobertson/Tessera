#include "helpers.hpp"

#include <catch2/catch_test_macros.hpp>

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
    e.detail.contact->callsign.clear();
    e.detail.track = Track{400.0, -1.0, {}};
    const auto issues = validate(e);
    CHECK(has_issue(issues, "callsign", Severity::warning));
    CHECK(has_issue(issues, "course", Severity::warning));
    CHECK(has_issue(issues, "speed", Severity::warning));
}
