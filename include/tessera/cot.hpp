// Cursor on Target (CoT) event model, parser, validator and writer.
#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tessera::cot {

using TimePoint = std::chrono::sys_time<std::chrono::milliseconds>;

// CoT uses 9999999 to mean "unknown" for height and error values.
inline constexpr double unknown = 9999999.0;

// An attribute this library doesn't model, kept so it can be written back.
struct Attribute {
    std::string name;
    std::string value;
    bool operator==(const Attribute&) const = default;
};

struct Point {
    double lat = 0.0;
    double lon = 0.0;
    double hae = unknown;  // height above ellipsoid, metres
    double ce = unknown;   // circular error, metres
    double le = unknown;   // linear (vertical) error, metres
    std::vector<Attribute> other;
    bool operator==(const Point&) const = default;
};

struct Contact {
    std::optional<std::string> callsign;  // not written when absent
    std::optional<std::string> endpoint;  // e.g. "192.168.1.10:4242:tcp"
    std::vector<Attribute> other;         // phone, emailAddress, xmppUsername...
    bool operator==(const Contact&) const = default;
};

struct Group {  // <__group name="Cyan" role="Team Member"/>
    std::string name;
    std::string role;
    std::vector<Attribute> other;
    bool operator==(const Group&) const = default;
};

struct Track {
    std::optional<double> course;  // degrees true; not written when absent
    std::optional<double> speed;   // metres per second; not written when absent
    std::vector<Attribute> other;
    bool operator==(const Track&) const = default;
};

struct Remarks {
    Remarks() = default;
    Remarks(std::string t) : text(std::move(t)) {}  // NOLINT: implicit on purpose
    Remarks(const char* t) : text(t) {}             // NOLINT
    std::string text;
    std::vector<Attribute> other;  // ATAK adds source, time and to
    bool operator==(const Remarks&) const = default;
};

struct Detail {
    std::optional<Contact> contact;
    std::optional<Group> group;
    std::optional<Track> track;
    std::optional<Remarks> remarks;
    // Children of <detail> this library doesn't model, kept as raw XML and
    // written back unchanged. Together with the `other` attributes above,
    // this means relaying a message keeps its content. Markup nested inside
    // a modelled element (such as tags inside <remarks>) is not kept; parse
    // warns when it drops some. A fragment that isn't well-formed XML is an
    // error in validate() and is left out by to_xml().
    std::vector<std::string> extra;
    std::vector<Attribute> other;  // attributes on <detail> itself
    bool operator==(const Detail&) const = default;
};

struct Event {
    std::string version = "2.0";
    std::string uid;
    std::string type;  // e.g. "a-f-G-U-C": atom, friendly, ground, unit, combat
    std::string how;   // e.g. "m-g": machine, GPS
    TimePoint time{};
    TimePoint start{};
    TimePoint stale{};
    Point point;
    Detail detail;
    std::vector<Attribute> other;  // access, qos, opex and any other <event> attribute
    // Children of <event> other than the first <point> and the first
    // <detail> (a second <detail>, for example), as raw XML. Written back
    // after <detail>.
    std::vector<std::string> extra;
    bool operator==(const Event&) const = default;
};

enum class Severity { warning, error };

struct Issue {
    Severity severity;
    std::string field;    // attribute or element the issue is about
    std::string message;
};

struct ParseResult {
    std::optional<Event> event;  // set whenever the XML had an <event> root
    std::vector<Issue> issues;   // parse and validation issues

    // True when an event was read and no issue is an error.
    [[nodiscard]] bool ok() const;
};

// Parses one CoT XML document. Never throws on bad input: problems come back
// as issues. The event is validated as part of parsing. A document with more
// than one root element, a repeated attribute or a control character that
// XML 1.0 forbids is an error, since other CoT parsers reject those too.
[[nodiscard]] ParseResult parse(std::string_view xml);

// Checks an event against the CoT 2.0 base schema rules.
[[nodiscard]] std::vector<Issue> validate(const Event& event);

// Serialises an event. Compact by default, which is what goes on the wire.
[[nodiscard]] std::string to_xml(const Event& event, bool pretty = false);

// True for a dash-separated CoT type such as "a-f-G-U-C" or "b-t-f".
[[nodiscard]] bool is_valid_type(std::string_view type);

// ISO 8601 / XML Schema dateTime, e.g. "2026-12-15T18:30:00.000Z". Times
// that fall outside the years 0000..9999 once converted to UTC are rejected,
// since format_time can't write them as a 4-digit year.
[[nodiscard]] std::optional<TimePoint> parse_time(std::string_view text);
[[nodiscard]] std::string format_time(TimePoint tp);

[[nodiscard]] TimePoint now();

// A friendly ground unit position report, the message ATAK sends every few
// seconds for each device on the network.
[[nodiscard]] Event make_position_report(std::string uid, std::string callsign,
                                         double lat, double lon,
                                         std::chrono::seconds stale_after = std::chrono::seconds{60},
                                         TimePoint at = now());

}  // namespace tessera::cot
