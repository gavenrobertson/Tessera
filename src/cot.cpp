#include "tessera/cot.hpp"

#include <pugixml.hpp>

#include <algorithm>
#include <cctype>
#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <initializer_list>
#include <optional>
#include <utility>

namespace tessera::cot {
namespace {

using namespace std::chrono;

struct StringWriter final : pugi::xml_writer {
    std::string out;
    void write(const void* data, std::size_t size) override {
        out.append(static_cast<const char*>(data), size);
    }
};

std::string_view trim(std::string_view s) {
    constexpr std::string_view ws = " \t\r\n";
    const auto b = s.find_first_not_of(ws);
    if (b == std::string_view::npos) return {};
    return s.substr(b, s.find_last_not_of(ws) - b + 1);
}

std::optional<double> to_double(std::string_view text) {
    text = trim(text);
    if (!text.empty() && text.front() == '+') {
        text.remove_prefix(1);
        // from_chars takes its own '-', which would let "+-5" through.
        if (!text.empty() && (text.front() == '-' || text.front() == '+')) return std::nullopt;
    }
    double value = 0.0;
    const auto* end = text.data() + text.size();
    const auto [ptr, ec] = std::from_chars(text.data(), end, value);
    if (ec != std::errc{} || ptr != end || !std::isfinite(value)) return std::nullopt;
    return value;
}

std::string from_double(double value) {
    std::array<char, 32> buf{};
    const auto [ptr, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), value);
    return ec == std::errc{} ? std::string(buf.data(), ptr) : std::string("0");
}

bool is_token(std::string_view s) {
    if (s.empty()) return false;
    std::size_t start = 0;
    while (true) {
        const auto dash = s.find('-', start);
        const auto part = s.substr(start, dash == std::string_view::npos ? std::string_view::npos : dash - start);
        if (part.empty()) return false;
        for (const char c : part) {
            const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                            (c >= '0' && c <= '9') || c == '_' || c == '.';
            if (!ok) return false;
        }
        if (dash == std::string_view::npos) return true;
        start = dash + 1;
    }
}

class Reader {
public:
    explicit Reader(std::vector<Issue>& issues) : issues_(issues) {}

    void error(std::string field, std::string message) {
        issues_.push_back({Severity::error, std::move(field), std::move(message)});
    }
    void warning(std::string field, std::string message) {
        issues_.push_back({Severity::warning, std::move(field), std::move(message)});
    }

    std::string text(pugi::xml_node node, const char* name) {
        const auto attr = node.attribute(name);
        if (!attr) error(name, std::format("<{}> is missing the '{}' attribute", node.name(), name));
        return attr.value();
    }

    TimePoint time(pugi::xml_node node, const char* name) {
        const auto attr = node.attribute(name);
        if (!attr) {
            error(name, std::format("<{}> is missing the '{}' attribute", node.name(), name));
            return {};
        }
        if (auto tp = parse_time(attr.value())) return *tp;
        error(name, std::format("'{}' is not an ISO 8601 time like 2026-12-15T18:30:00Z", attr.value()));
        return {};
    }

    // Reads a number. `fallback` is used, with a warning, when the attribute
    // is optional in practice and missing; without one, missing is an error.
    double number(pugi::xml_node node, const char* name, std::optional<double> fallback = std::nullopt) {
        const auto attr = node.attribute(name);
        if (!attr) {
            if (fallback) {
                warning(name, std::format("<{}> has no '{}'; using {}", node.name(), name, from_double(*fallback)));
                return *fallback;
            }
            error(name, std::format("<{}> is missing the '{}' attribute", node.name(), name));
            return 0.0;
        }
        if (auto v = to_double(attr.value())) return *v;
        error(name, std::format("'{}' in {}.{} is not a number", attr.value(), node.name(), name));
        return fallback.value_or(0.0);
    }

    // Reads a number that may be absent. Missing gives a warning and no
    // value, so nothing is invented when the event is written back.
    std::optional<double> optional_number(pugi::xml_node node, const char* name) {
        const auto attr = node.attribute(name);
        if (!attr) {
            warning(name, std::format("<{}> has no '{}'; leaving it unknown", node.name(), name));
            return std::nullopt;
        }
        if (auto v = to_double(attr.value())) return v;
        error(name, std::format("'{}' in {}.{} is not a number", attr.value(), node.name(), name));
        return std::nullopt;
    }

    // Warns when a modelled element has child elements, which aren't kept.
    void nested(pugi::xml_node node) {
        for (const auto child : node.children()) {
            if (child.type() == pugi::node_element) {
                warning(node.name(), std::format("<{}> has child elements; they are not kept", node.name()));
                return;
            }
        }
    }

private:
    std::vector<Issue>& issues_;
};

std::string raw_xml(pugi::xml_node node) {
    StringWriter w;
    node.print(w, "", pugi::format_raw);
    return std::move(w.out);
}

std::vector<Attribute> other_attributes(pugi::xml_node node, std::initializer_list<std::string_view> modelled) {
    std::vector<Attribute> out;
    for (const auto a : node.attributes()) {
        if (std::find(modelled.begin(), modelled.end(), std::string_view(a.name())) == modelled.end()) {
            out.push_back({a.name(), a.value()});
        }
    }
    return out;
}

void write_attributes(pugi::xml_node node, const std::vector<Attribute>& attrs) {
    for (const auto& a : attrs) node.append_attribute(a.name.c_str()) = a.value.c_str();
}

void set_if(pugi::xml_node node, const char* name, const std::string& value, bool present) {
    if (present) node.append_attribute(name) = value.c_str();
}

Detail read_detail(pugi::xml_node node, Reader& r) {
    Detail d;
    d.other = other_attributes(node, {});
    for (const auto child : node.children()) {
        if (child.type() != pugi::node_element) continue;
        const std::string_view name = child.name();
        if (name == "contact" && !d.contact) {
            Contact c{std::nullopt, std::nullopt, other_attributes(child, {"callsign", "endpoint"})};
            if (const auto cs = child.attribute("callsign")) c.callsign = cs.value();
            if (const auto ep = child.attribute("endpoint")) c.endpoint = ep.value();
            r.nested(child);
            d.contact = std::move(c);
        } else if (name == "__group" && !d.group) {
            d.group = Group{child.attribute("name").value(), child.attribute("role").value(),
                            other_attributes(child, {"name", "role"})};
            r.nested(child);
        } else if (name == "track" && !d.track) {
            d.track = Track{r.optional_number(child, "course"), r.optional_number(child, "speed"),
                            other_attributes(child, {"course", "speed"})};
            r.nested(child);
        } else if (name == "remarks" && !d.remarks) {
            Remarks rem;
            for (const auto part : child.children()) {
                if (part.type() == pugi::node_pcdata || part.type() == pugi::node_cdata) rem.text += part.value();
            }
            rem.other = other_attributes(child, {});
            r.nested(child);
            d.remarks = std::move(rem);
        } else {
            d.extra.push_back(raw_xml(child));
        }
    }
    return d;
}

std::optional<std::string> fragment_problem(const std::string& raw, pugi::xml_document& scratch);

// Appends a raw fragment only if it is well-formed and passes the same
// checks parse() applies; otherwise leaves it out entirely, so a broken
// fragment can't be half-written. validate() reports such fragments.
void append_fragment(pugi::xml_node parent, const std::string& raw) {
    pugi::xml_document scratch;
    if (fragment_problem(raw, scratch)) return;
    for (const auto child : scratch.children()) parent.append_copy(child);
}

// True if a raw fragment's first element is <detail>.
bool is_detail_fragment(std::string_view raw) {
    const auto at = raw.find_first_not_of(" \t\r\n");
    if (at == std::string_view::npos || !raw.substr(at).starts_with("<detail")) return false;
    const auto next = at + 7;
    return next < raw.size() && (raw[next] == '>' || raw[next] == '/' || raw[next] == ' ' || raw[next] == '\t' ||
                                 raw[next] == '\r' || raw[next] == '\n');
}

// `force` writes an empty <detail/>: when Event::extra holds another
// <detail>, it must stay second, or re-parsing would promote it to first.
void write_detail(pugi::xml_node event, const Detail& d, bool force) {
    const bool empty = !d.contact && !d.group && !d.track && !d.remarks && d.extra.empty() && d.other.empty();
    if (empty && !force) return;
    auto node = event.append_child("detail");
    write_attributes(node, d.other);
    if (d.contact) {
        auto c = node.append_child("contact");
        if (d.contact->callsign) c.append_attribute("callsign") = d.contact->callsign->c_str();
        if (d.contact->endpoint) c.append_attribute("endpoint") = d.contact->endpoint->c_str();
        write_attributes(c, d.contact->other);
    }
    if (d.group) {
        auto g = node.append_child("__group");
        set_if(g, "name", d.group->name, !d.group->name.empty());
        set_if(g, "role", d.group->role, !d.group->role.empty());
        write_attributes(g, d.group->other);
    }
    if (d.track) {
        auto t = node.append_child("track");
        if (d.track->course) t.append_attribute("course") = from_double(*d.track->course).c_str();
        if (d.track->speed) t.append_attribute("speed") = from_double(*d.track->speed).c_str();
        write_attributes(t, d.track->other);
    }
    if (d.remarks) {
        auto rem = node.append_child("remarks");
        write_attributes(rem, d.remarks->other);
        if (!d.remarks->text.empty()) rem.text() = d.remarks->text.c_str();
    }
    for (const auto& raw : d.extra) append_fragment(node, raw);
}

// XML 1.0 allows tab, newline and carriage return, but no other C0 control
// character, even as a character reference. pugixml decodes them anyway.
bool has_forbidden_control(std::string_view s) {
    return std::any_of(s.begin(), s.end(), [](char c) {
        const auto u = static_cast<unsigned char>(c);
        return u < 0x20 && u != '\t' && u != '\n' && u != '\r';
    });
}

// Checks an element and everything under it for things pugixml accepts but
// other XML parsers (including TAK Server's) reject. Returns a message, or
// nothing.
std::optional<std::string> element_problem(pugi::xml_node root) {
    std::vector<pugi::xml_node> stack{root};
    std::vector<std::string_view> names;
    while (!stack.empty()) {
        const auto node = stack.back();
        stack.pop_back();
        if (node.type() == pugi::node_pcdata || node.type() == pugi::node_cdata) {
            if (has_forbidden_control(node.value())) return "a control character XML doesn't allow";
            continue;
        }
        if (node.type() != pugi::node_element) continue;
        names.clear();
        for (const auto a : node.attributes()) {
            if (has_forbidden_control(a.value())) {
                return std::format("a control character XML doesn't allow in {}.{}", node.name(), a.name());
            }
            names.emplace_back(a.name());
        }
        std::sort(names.begin(), names.end());
        if (const auto dup = std::adjacent_find(names.begin(), names.end()); dup != names.end()) {
            return std::format("a repeated '{}' attribute on <{}>", *dup, node.name());
        }
        for (const auto child : node.children()) stack.push_back(child);
    }
    return std::nullopt;
}

// The same checks for a whole document, which must also have a single root.
std::optional<std::string> document_problem(const pugi::xml_document& doc) {
    int roots = 0;
    for (const auto n : doc.children()) {
        if (n.type() == pugi::node_element) ++roots;
        if (n.type() == pugi::node_pcdata || n.type() == pugi::node_cdata) return "text outside the root element";
    }
    if (roots > 1) return "more than one root element";
    return element_problem(doc.document_element());
}

// Checks a raw fragment from Detail::extra or Event::extra: well-formed,
// only elements at the top level, and no problem parse() would reject.
std::optional<std::string> fragment_problem(const std::string& raw, pugi::xml_document& scratch) {
    // parse_fragment keeps top-level text, so it can be reported rather than dropped.
    const auto loaded = scratch.load_buffer(raw.data(), raw.size(), pugi::parse_default | pugi::parse_fragment,
                                            pugi::encoding_utf8);
    if (!loaded) return std::format("is not well-formed XML ({})", loaded.description());
    for (const auto n : scratch.children()) {
        if (n.type() != pugi::node_element) return std::string("has content outside an element");
        if (auto problem = element_problem(n)) return "has " + *problem;
    }
    return std::nullopt;
}

// A conservative XML 1.0 Name check: ASCII name characters, plus any byte
// of a multi-byte UTF-8 sequence (which covers the non-ASCII name ranges).
bool is_xml_name(std::string_view n) {
    if (n.empty()) return false;
    const auto start = [](unsigned char c) { return std::isalpha(c) || c == '_' || c == ':' || c >= 0x80; };
    const auto rest = [&](unsigned char c) { return start(c) || std::isdigit(c) || c == '-' || c == '.'; };
    if (!start(static_cast<unsigned char>(n.front()))) return false;
    return std::all_of(n.begin() + 1, n.end(), [&](char c) { return rest(static_cast<unsigned char>(c)); });
}

// The years format_time can write as four digits.
constexpr TimePoint earliest_time{sys_days{year{0} / January / 1}};
constexpr TimePoint latest_time{sys_days{year{9999} / December / 31} + days{1} - milliseconds{1}};

// Second-letter affiliation and third-letter battle dimension of an "a-" atom.
constexpr std::string_view affiliations = "pufanshjkox";
constexpr std::string_view dimensions = "PAGSUXF";

}  // namespace

bool ParseResult::ok() const {
    return event && std::none_of(issues.begin(), issues.end(),
                                 [](const Issue& i) { return i.severity == Severity::error; });
}

bool is_valid_type(std::string_view type) { return is_token(type); }

TimePoint now() { return time_point_cast<milliseconds>(system_clock::now()); }

std::optional<TimePoint> parse_time(std::string_view s) {
    s = trim(s);
    const auto digits = [&](std::size_t pos, std::size_t len, int& out) {
        if (pos + len > s.size()) return false;
        out = 0;
        for (std::size_t i = pos; i < pos + len; ++i) {
            if (s[i] < '0' || s[i] > '9') return false;
            out = out * 10 + (s[i] - '0');
        }
        return true;
    };
    const auto at = [&](std::size_t pos, char c) { return pos < s.size() && s[pos] == c; };

    int Y = 0, M = 0, D = 0, h = 0, m = 0, sec = 0;
    if (!digits(0, 4, Y) || !at(4, '-') || !digits(5, 2, M) || !at(7, '-') || !digits(8, 2, D) ||
        !(at(10, 'T') || at(10, 't')) || !digits(11, 2, h) || !at(13, ':') || !digits(14, 2, m) ||
        !at(16, ':') || !digits(17, 2, sec)) {
        return std::nullopt;
    }
    if (h > 23 || m > 59 || sec > 60) return std::nullopt;
    if (sec == 60) sec = 59;  // a leap second; chrono's sys_time has none

    std::size_t p = 19;
    int ms = 0;
    if (at(p, '.')) {
        ++p;
        int count = 0;
        while (p < s.size() && s[p] >= '0' && s[p] <= '9') {
            if (count < 3) ms = ms * 10 + (s[p] - '0');
            ++count;
            ++p;
        }
        if (count == 0) return std::nullopt;
        for (; count < 3; ++count) ms *= 10;
    }

    minutes offset{0};
    if (at(p, 'Z') || at(p, 'z')) {
        ++p;
    } else if (at(p, '+') || at(p, '-')) {
        int oh = 0, om = 0;
        if (!digits(p + 1, 2, oh) || !at(p + 3, ':') || !digits(p + 4, 2, om) || oh > 23 || om > 59) {
            return std::nullopt;
        }
        offset = hours{oh} + minutes{om};
        if (s[p] == '-') offset = -offset;
        p += 6;
    } else {
        return std::nullopt;  // CoT requires an explicit zone
    }
    if (p != s.size()) return std::nullopt;

    const year_month_day ymd{year{Y}, month{static_cast<unsigned>(M)}, day{static_cast<unsigned>(D)}};
    if (!ymd.ok()) return std::nullopt;
    const TimePoint tp = sys_days{ymd} + hours{h} + minutes{m} + seconds{sec} + milliseconds{ms} - offset;
    // An offset can push 9999-12-31 or 0000-01-01 into a year format_time
    // can't write, so the relayed message would no longer parse.
    if (tp < earliest_time || tp > latest_time) return std::nullopt;
    return tp;
}

std::string format_time(TimePoint tp) {
    const auto day_start = floor<days>(tp);
    const year_month_day ymd{day_start};
    const hh_mm_ss hms{tp - day_start};
    return std::format("{:04}-{:02}-{:02}T{:02}:{:02}:{:02}.{:03}Z", static_cast<int>(ymd.year()),
                       static_cast<unsigned>(ymd.month()), static_cast<unsigned>(ymd.day()),
                       hms.hours().count(), hms.minutes().count(), hms.seconds().count(),
                       hms.subseconds().count());
}

ParseResult parse(std::string_view xml) {
    ParseResult result;
    Reader r(result.issues);

    pugi::xml_document doc;
    const auto loaded = doc.load_buffer(xml.data(), xml.size(), pugi::parse_default, pugi::encoding_utf8);
    if (!loaded) {
        r.error("xml", std::format("malformed XML at byte {}: {}", loaded.offset, loaded.description()));
        return result;
    }
    if (const auto problem = document_problem(doc)) {
        r.error("xml", "the document has " + *problem);
        return result;
    }
    const auto ev = doc.document_element();
    if (std::string_view(ev.name()) != "event") {
        r.error("xml", std::format("root element is <{}>, expected <event>", ev.name()));
        return result;
    }

    Event e;
    if (const auto v = ev.attribute("version")) {
        e.version = v.value();
    } else {
        r.warning("version", "<event> has no 'version'; assuming 2.0");
    }
    e.uid = r.text(ev, "uid");
    e.type = r.text(ev, "type");
    e.how = r.text(ev, "how");
    e.time = r.time(ev, "time");
    e.start = r.time(ev, "start");
    e.stale = r.time(ev, "stale");
    e.other = other_attributes(ev, {"version", "uid", "type", "how", "time", "start", "stale"});

    const auto pt = ev.child("point");
    if (pt) {
        e.point.lat = r.number(pt, "lat");
        e.point.lon = r.number(pt, "lon");
        e.point.hae = r.number(pt, "hae", unknown);
        e.point.ce = r.number(pt, "ce", unknown);
        e.point.le = r.number(pt, "le", unknown);
        e.point.other = other_attributes(pt, {"lat", "lon", "hae", "ce", "le"});
        r.nested(pt);
    } else {
        r.error("point", "<event> has no <point> element");
    }
    const auto d = ev.child("detail");
    if (d) e.detail = read_detail(d, r);

    // Anything else under <event>, such as a second <detail>, is kept as is.
    for (const auto child : ev.children()) {
        if (child.type() == pugi::node_element && child != pt && child != d) e.extra.push_back(raw_xml(child));
    }

    // Validate the model too, skipping fields the parser already reported.
    for (auto& issue : validate(e)) {
        const bool seen = std::any_of(result.issues.begin(), result.issues.end(),
                                      [&](const Issue& i) { return i.field == issue.field; });
        if (!seen) result.issues.push_back(std::move(issue));
    }
    result.event = std::move(e);
    return result;
}

std::vector<Issue> validate(const Event& e) {
    std::vector<Issue> out;
    Reader r(out);

    if (e.version != "2.0") r.warning("version", std::format("version is '{}', expected 2.0", e.version));
    if (e.uid.empty()) r.error("uid", "uid is empty");

    if (!is_valid_type(e.type)) {
        r.error("type", std::format("type '{}' is not a dash-separated CoT type such as a-f-G-U-C", e.type));
    } else if (e.type.starts_with("a-")) {
        if (e.type.size() < 3 || (e.type.size() > 3 && e.type[3] != '-') ||
            affiliations.find(e.type[2]) == std::string_view::npos) {
            r.warning("type", std::format("type '{}' has an unknown affiliation (expected one of {})",
                                          e.type, affiliations));
        } else if (e.type.size() >= 5 && dimensions.find(e.type[4]) == std::string_view::npos) {
            r.warning("type", std::format("type '{}' has an unknown battle dimension (expected one of {})",
                                          e.type, dimensions));
        }
    }

    if (!is_token(e.how)) r.error("how", std::format("how '{}' is not a code such as m-g or h-e", e.how));

    const auto& p = e.point;
    if (!(p.lat >= -90.0 && p.lat <= 90.0)) r.error("lat", std::format("lat {} is outside -90..90", p.lat));
    if (!(p.lon >= -180.0 && p.lon <= 180.0)) r.error("lon", std::format("lon {} is outside -180..180", p.lon));
    if (!std::isfinite(p.hae)) r.error("hae", "hae is not a finite number");
    // Non-finite values would be written as "inf" or "nan", which parse() rejects.
    if (!(std::isfinite(p.ce) && p.ce >= 0.0)) r.error("ce", std::format("ce {} must be a finite number, zero or more", p.ce));
    if (!(std::isfinite(p.le) && p.le >= 0.0)) r.error("le", std::format("le {} must be a finite number, zero or more", p.le));

    for (const auto& [field, tp] : {std::pair{"time", e.time}, std::pair{"start", e.start}, std::pair{"stale", e.stale}}) {
        if (tp < earliest_time || tp > latest_time) {
            r.error(field, std::format("{} is outside the years 0000..9999", field));
        }
    }

    if (e.stale <= e.start) {
        r.error("stale", std::format("stale {} is not after start {}", format_time(e.stale), format_time(e.start)));
    }
    if (e.start < e.time) {
        r.warning("start", std::format("start {} is before time {}", format_time(e.start), format_time(e.time)));
    }

    if (const auto& c = e.detail.contact) {
        if (!c->callsign) {
            r.warning("callsign", "<contact> has no callsign");
        } else if (c->callsign->empty()) {
            r.warning("callsign", "<contact> has an empty callsign");
        }
    }
    if (const auto& t = e.detail.track) {
        if (t->course && !std::isfinite(*t->course)) {
            r.error("course", "course is not a finite number");
        } else if (t->course && !(*t->course >= 0.0 && *t->course < 360.0)) {
            r.warning("course", std::format("course {} is outside 0..360", *t->course));
        }
        if (t->speed && !std::isfinite(*t->speed)) {
            r.error("speed", "speed is not a finite number");
        } else if (t->speed && !(*t->speed >= 0.0)) {
            r.warning("speed", std::format("speed {} is negative", *t->speed));
        }
    }

    // Strings pugixml would write as a character reference that XML 1.0,
    // and so parse() and TAK Server, reject.
    const auto text = [&](std::string_view field, std::string_view value) {
        if (has_forbidden_control(value)) {
            r.error(std::string(field), std::format("{} has a control character XML doesn't allow", field));
        }
    };
    // Extra attributes must be writable: a valid XML name, not repeated, and
    // not one the element already writes itself.
    const auto others = [&](std::string_view element, const std::vector<Attribute>& attrs,
                            std::initializer_list<std::string_view> modelled) {
        for (std::size_t i = 0; i < attrs.size(); ++i) {
            const auto& a = attrs[i];
            const bool repeated = std::any_of(attrs.begin(), attrs.begin() + static_cast<std::ptrdiff_t>(i),
                                              [&](const Attribute& b) { return b.name == a.name; });
            if (!is_xml_name(a.name)) {
                r.error("other", std::format("<{}> has an extra attribute whose name isn't a valid XML name", element));
            } else if (repeated || std::find(modelled.begin(), modelled.end(), a.name) != modelled.end()) {
                r.error(a.name, std::format("<{}> would have the attribute '{}' twice", element, a.name));
            }
            text(a.name, a.value);
        }
    };
    text("version", e.version);
    text("uid", e.uid);
    others("event", e.other, {"version", "uid", "type", "how", "time", "start", "stale"});
    others("point", e.point.other, {"lat", "lon", "hae", "ce", "le"});
    if (const auto& c = e.detail.contact) {
        if (c->callsign) text("callsign", *c->callsign);
        if (c->endpoint) text("endpoint", *c->endpoint);
        others("contact", c->other, {"callsign", "endpoint"});
    }
    if (const auto& g = e.detail.group) {
        text("group", g->name);
        text("group", g->role);
        others("__group", g->other, {"name", "role"});
    }
    if (const auto& t = e.detail.track) others("track", t->other, {"course", "speed"});
    others("detail", e.detail.other, {});
    if (const auto& rem = e.detail.remarks) {
        text("remarks", rem->text);
        others("remarks", rem->other, {});
    }

    // Raw fragments must be well-formed, or to_xml leaves them out.
    const auto fragments = [&](std::string_view where, const std::vector<std::string>& raws) {
        for (std::size_t i = 0; i < raws.size(); ++i) {
            pugi::xml_document scratch;
            if (const auto problem = fragment_problem(raws[i], scratch)) {
                r.error("extra", std::format("{}.extra[{}] {}; it is left out of the XML", where, i, *problem));
            }
        }
    };
    fragments("detail", e.detail.extra);
    fragments("event", e.extra);
    return out;
}

std::string to_xml(const Event& e, bool pretty) {
    pugi::xml_document doc;
    auto decl = doc.append_child(pugi::node_declaration);
    decl.append_attribute("version") = "1.0";
    decl.append_attribute("encoding") = "UTF-8";
    decl.append_attribute("standalone") = "yes";

    auto ev = doc.append_child("event");
    ev.append_attribute("version") = e.version.c_str();
    ev.append_attribute("uid") = e.uid.c_str();
    ev.append_attribute("type") = e.type.c_str();
    ev.append_attribute("how") = e.how.c_str();
    ev.append_attribute("time") = format_time(e.time).c_str();
    ev.append_attribute("start") = format_time(e.start).c_str();
    ev.append_attribute("stale") = format_time(e.stale).c_str();
    write_attributes(ev, e.other);

    auto pt = ev.append_child("point");
    pt.append_attribute("lat") = from_double(e.point.lat).c_str();
    pt.append_attribute("lon") = from_double(e.point.lon).c_str();
    pt.append_attribute("hae") = from_double(e.point.hae).c_str();
    pt.append_attribute("ce") = from_double(e.point.ce).c_str();
    pt.append_attribute("le") = from_double(e.point.le).c_str();
    write_attributes(pt, e.point.other);

    write_detail(ev, e.detail, std::any_of(e.extra.begin(), e.extra.end(), is_detail_fragment));
    for (const auto& raw : e.extra) append_fragment(ev, raw);

    StringWriter w;
    doc.save(w, "  ", pretty ? pugi::format_indent : pugi::format_raw, pugi::encoding_utf8);
    return std::move(w.out);
}

Event make_position_report(std::string uid, std::string callsign, double lat, double lon,
                           std::chrono::seconds stale_after, TimePoint at) {
    Event e;
    e.uid = std::move(uid);
    e.type = "a-f-G-U-C";
    e.how = "m-g";
    e.time = at;
    e.start = at;
    e.stale = at + stale_after;
    e.point.lat = lat;
    e.point.lon = lon;
    e.detail.contact = Contact{std::move(callsign), std::nullopt, {}};
    return e;
}

}  // namespace tessera::cot
