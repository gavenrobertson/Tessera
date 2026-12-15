#pragma once

#include "tessera/cot.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>

inline std::string read_fixture(std::string_view name) {
    std::ifstream in(std::string(TESSERA_TEST_DATA) + "/" + std::string(name), std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

inline bool has_issue(const std::vector<tessera::cot::Issue>& issues, std::string_view field,
                      tessera::cot::Severity severity) {
    return std::any_of(issues.begin(), issues.end(), [&](const auto& i) {
        return i.field == field && i.severity == severity;
    });
}
