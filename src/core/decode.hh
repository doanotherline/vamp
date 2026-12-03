#pragma once
#include <core/types.hh>

namespace core {
#pragma region instruction decoding

    [[nodiscard]] bool read_member_offset(address function, std::size_t window, std::int32_t& offset);

#pragma endregion
}
