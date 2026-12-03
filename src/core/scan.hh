#pragma once
#include <core/module.hh>
#include <string_view>
#include <vector>

namespace core {
#pragma region pattern scanning

    [[nodiscard]] std::vector<address> find_pattern(const section_span& region, std::string_view pattern);

#pragma endregion
}
