// libFuzzer target: parse() must never crash, hang or leak on any input,
// and anything it accepts must survive a write and re-parse.
#include "tessera/cot.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const std::string_view input(reinterpret_cast<const char*>(data), size);
    const auto result = tessera::cot::parse(input);
    if (result.ok()) {
        const auto again = tessera::cot::parse(tessera::cot::to_xml(*result.event));
        if (!again.event) std::abort();
    }
    return 0;
}
