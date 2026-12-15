// The validator for the browser: one C function that returns exactly the
// lines `tessera validate FILE` prints, so the page can check messages a
// visitor writes with the same parser the command-line tool uses.
#include <tessera/cot.hpp>

#include <string>
#include <string_view>

namespace {

// Same rule as the CLI: control characters become '?' so a message can't
// smuggle anything odd into the output.
std::string printable(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto c = static_cast<unsigned char>(text[i]);
        if (c < 0x20 || c == 0x7f) {
            out += '?';
        } else if (c == 0xc2 && i + 1 < text.size() && static_cast<unsigned char>(text[i + 1]) >= 0x80 &&
                   static_cast<unsigned char>(text[i + 1]) < 0xa0) {
            out += '?';
            ++i;
        } else {
            out += static_cast<char>(c);
        }
    }
    return out;
}

}  // namespace

extern "C" {

// Returns "0\n" or "1\n" (the CLI's exit code) followed by its output lines.
// The returned pointer stays valid until the next call.
const char* tessera_validate(const char* xml, const char* name) {
    static std::string out;
    const auto result = tessera::cot::parse(xml);
    std::string lines;
    for (const auto& i : result.issues) {
        lines += i.severity == tessera::cot::Severity::error ? "error  " : "warning";
        lines += "  " + printable(i.field) + ": " + printable(i.message) + '\n';
    }
    lines += std::string(name) + (result.ok() ? ": ok\n" : ": invalid\n");
    out = (result.ok() ? "0\n" : "1\n") + lines;
    return out.c_str();
}

}  // extern "C"
