#include "tessera/cot.hpp"

#include <pugixml.hpp>

#include <algorithm>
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
    if (!text.empty() && text.front() == '+') text.remove_prefix(1);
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

private:
    std::vector<Issue>& issues_;
};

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
    for (const auto child : node.children()) {
        if (child.type() != pugi::node_element) continue;
        const std::string_view name = child.name();
        if (name == "contact" && !d.contact) {
            Contact c{child.attribute("callsign").value(), std::nullopt, other_attributes(child, {"callsign", "endpoint"})};
            if (const auto ep = child.attribute("endpoint")) c.endpoint = ep.value();
            d.contact = std::move(c);
        } else if (name == "__group" && !d.group) {
            d.group = Group{child.attribute("name").value(), child.attribute("role").value(),
                            other_attributes(child, {"name", "role"})};
        } else if (name == "track" && !d.track) {
            d.track = Track{r.number(child, "course", 0.0), r.number(child, "speed", 0.0),
                            other_attributes(child, {"course", "speed"})};
        } else if (name == "remarks" && !d.remarks) {
            Remarks rem;
            for (const auto part : child.children()) {
                if (part.type() == pugi::node_pcdata || part.type() == pugi::node_cdata) rem.text += part.value();
            }
            rem.other = other_attributes(child, {});
            d.remarks = std::move(rem);
        } else {
            StringWriter w;
            child.print(w, "", pugi::format_raw);
            d.extra.push_back(std::move(w.out));
        }
    }
    return d;
}

void write_detail(pugi::xml_node event, const Detail& d) {
    const bool empty = !d.contact && !d.group && !d.track && !d.remarks && d.extra.empty();
    if (empty) return;
    auto node = event.append_child("detail");
    if (d.contact) {
        auto c = node.append_child("contact");
        c.append_attribute("callsign") = d.contact->callsign.c_str();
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
        t.append_attribute("course") = from_double(d.track->course).c_str();
        t.append_attribute("speed") = from_double(d.track->speed).c_str();
        write_attributes(t, d.track->other);
    }
    if (d.remarks) {
        auto rem = node.append_child("remarks");
        write_attributes(rem, d.remarks->other);
        if (!d.remarks->text.empty()) rem.text() = d.remarks->text.c_str();
    }
    for (const auto& raw : d.extra) {
        // A fragment that doesn't parse is dropped rather than corrupting
        // the whole message.
        (void)node.append_buffer(raw.data(), raw.size());
    }
}

// XML 1.0 allows tab, newline and carriage return, but no other C0 control
// character, even as a character reference. pugixml decodes them anyway.
bool has_forbidden_control(std::string_view s) {
    return std::any_of(s.begin(), s.end(), [](char c) {
        const auto u = static_cast<unsigned char>(c);
        return u < 0x20 && u != '\t' && u != '\n' && u != '\r';
    });
}

// Checks the whole document for things pugixml accepts but other XML
// parsers (including TAK Server's) reject. Returns a message, or nothing.
std::optional<std::string> document_problem(const pugi::xml_document& doc) {
    int roots = 0;
    for (const auto n : doc.children()) {
        if (n.type() == pugi::node_element) ++roots;
        if (n.type() == pugi::node_pcdata || n.type() == pugi::node_cdata) return "text outside the root element";
    }
    if (roots > 1) return "more than one root element";

    std::vector<pugi::xml_node> stack{doc.document_element()};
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
    return sys_days{ymd} + hours{h} + minutes{m} + seconds{sec} + milliseconds{ms} - offset;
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

    if (const auto pt = ev.child("point")) {
        e.point.lat = r.number(pt, "lat");
        e.point.lon = r.number(pt, "lon");
        e.point.hae = r.number(pt, "hae", unknown);
        e.point.ce = r.number(pt, "ce", unknown);
        e.point.le = r.number(pt, "le", unknown);
    } else {
        r.error("point", "<event> has no <point> element");
    }
    if (const auto d = ev.child("detail")) e.detail = read_detail(d, r);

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
    if (!(p.ce >= 0.0)) r.error("ce", std::format("ce {} must be zero or more", p.ce));
    if (!(p.le >= 0.0)) r.error("le", std::format("le {} must be zero or more", p.le));

    if (e.stale <= e.start) {
        r.error("stale", std::format("stale {} is not after start {}", format_time(e.stale), format_time(e.start)));
    }
    if (e.start < e.time) {
        r.warning("start", std::format("start {} is before time {}", format_time(e.start), format_time(e.time)));
    }

    if (e.detail.contact && e.detail.contact->callsign.empty()) {
        r.warning("callsign", "<contact> has an empty callsign");
    }
    if (const auto& t = e.detail.track) {
        if (!(t->course >= 0.0 && t->course < 360.0)) {
            r.warning("course", std::format("course {} is outside 0..360", t->course));
        }
        if (!(t->speed >= 0.0)) r.warning("speed", std::format("speed {} is negative", t->speed));
    }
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

    auto pt = ev.append_child("point");
    pt.append_attribute("lat") = from_double(e.point.lat).c_str();
    pt.append_attribute("lon") = from_double(e.point.lon).c_str();
    pt.append_attribute("hae") = from_double(e.point.hae).c_str();
    pt.append_attribute("ce") = from_double(e.point.ce).c_str();
    pt.append_attribute("le") = from_double(e.point.le).c_str();

    write_detail(ev, e.detail);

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
