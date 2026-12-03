#pragma once
#include <core/memory.hh>
#include <source2/sdk.hh>
#include <string>

namespace source2 {
#pragma region limits

    inline constexpr std::size_t chain_ceiling = 4096;
    inline constexpr std::uint32_t scope_count_ceiling = 512;

#pragma endregion

#pragma region binding reads

    [[nodiscard]] inline std::string text_at(const void* pointer) { return core::read_string(core::addr_of(pointer)); }

    [[nodiscard]] inline bool is_scope_readable(const void* scope) noexcept { return core::is_readable(core::addr_of(scope), scope_extent); }

    [[nodiscard]] inline std::uint32_t read_count(core::address at, std::ptrdiff_t offset, std::size_t width) {
        if (width == 1) return core::read<std::uint8_t>(at + offset, 0);
        return core::read<std::uint16_t>(at + offset, 0);
    }

    [[nodiscard]] inline bool is_plausible_type(const CSchemaType* type) {
        if (!core::is_readable(core::addr_of(type), sizeof(CSchemaType))) return false;
        if (type->m_unTypeCategory > static_cast<std::uint8_t>(model::type_category::none)) return false;
        return !text_at(type->m_pszName).empty();
    }

#pragma endregion
}
