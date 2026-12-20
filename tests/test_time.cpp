#include "tessera/cot.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace std::chrono;
using tessera::cot::format_time;
using tessera::cot::parse_time;

TEST_CASE("parses Z times with and without fractions") {
    const auto expected = sys_days{2026y / December / 15} + 18h + 30min;
    CHECK(parse_time("2026-12-15T18:30:00Z") == expected);
    CHECK(parse_time("2026-12-15T18:30:00.000Z") == expected);
    CHECK(parse_time("2026-12-15T18:30:00.25Z") == expected + 250ms);
    CHECK(parse_time("2026-12-15T18:30:00.123456789Z") == expected + 123ms);
}

TEST_CASE("applies numeric UTC offsets") {
    const auto utc = parse_time("2026-12-15T18:30:00Z");
    CHECK(parse_time("2026-12-15T12:30:00-06:00") == utc);
    CHECK(parse_time("2026-12-16T00:00:00+05:30") == utc);
}

TEST_CASE("rejects times CoT doesn't allow") {
    CHECK_FALSE(parse_time(""));
    CHECK_FALSE(parse_time("2026-12-15T18:30:00"));       // no zone
    CHECK_FALSE(parse_time("2026-12-15 18:30:00Z"));      // no T
    CHECK_FALSE(parse_time("2026-02-30T00:00:00Z"));      // no such day
    CHECK_FALSE(parse_time("2026-12-15T24:00:00Z"));
    CHECK_FALSE(parse_time("2026-12-15T18:30:00.Z"));
    CHECK_FALSE(parse_time("2026-12-15T18:30:00Zjunk"));
    CHECK_FALSE(parse_time("1700000000"));
}

TEST_CASE("formats with milliseconds and round-trips") {
    const auto tp = sys_days{2026y / March / 5} + 7h + 8min + 9s + 45ms;
    CHECK(format_time(tp) == "2026-03-05T07:08:09.045Z");
    CHECK(parse_time(format_time(tp)) == tp);
}

TEST_CASE("rejects times an offset moves outside years 0000..9999") {
    CHECK_FALSE(parse_time("9999-12-31T23:59:59-01:00"));
    CHECK_FALSE(parse_time("0000-01-01T00:00:00+01:00"));
    CHECK(parse_time("9999-12-31T23:59:59.999Z"));
    CHECK(parse_time("0000-01-01T00:00:00Z"));
    CHECK(parse_time("9999-12-31T22:59:59-01:00"));
}
