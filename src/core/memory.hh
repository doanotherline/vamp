#pragma once
#include <core/types.hh>
#include <string>
#include <windows.h>

namespace core {
    namespace detail {
        struct readable_span {
            address from = 0;
            address to = 0;
        };

        inline constexpr std::size_t span_cache_size = 16;
        inline readable_span span_cache[span_cache_size]{};
        inline std::size_t span_cursor = 0;

        inline constexpr address user_floor = 0x10000;
        inline constexpr address user_ceiling = static_cast<address>(sizeof(address) == 8 ? 0x7FFFFFFF0000ull : 0xFFFF0000ull);

        inline constexpr std::size_t string_ceiling = 4096;
        inline constexpr std::size_t unterminated = static_cast<std::size_t>(-1);
    }

#pragma region guarded reads

    inline void forget_readable_spans() noexcept {
        for (detail::readable_span& span : detail::span_cache) span = detail::readable_span{};
        detail::span_cursor = 0;
    }

    [[nodiscard]] inline bool is_readable(address value, std::size_t size = 1) noexcept {
        if (value < detail::user_floor || value >= detail::user_ceiling || size > detail::user_ceiling - value) return false;
        for (const detail::readable_span& span : detail::span_cache)
            if (value >= span.from && value + size <= span.to) return true;

        MEMORY_BASIC_INFORMATION region{};
        if (!VirtualQuery(reinterpret_cast<LPCVOID>(value), &region, sizeof(region))) return false;
        if (region.State != MEM_COMMIT) return false;
        if (region.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return false;

        const address start = reinterpret_cast<address>(region.BaseAddress);
        const address end = start + region.RegionSize;
        detail::span_cache[detail::span_cursor] = detail::readable_span{ start, end };
        detail::span_cursor = (detail::span_cursor + 1) % detail::span_cache_size;
        return value + size <= end;
    }

    template <class T> [[nodiscard]] inline T read(address value, T fallback = T{}) noexcept {
        if (!is_readable(value, sizeof(T))) return fallback;
        __try { return *reinterpret_cast<T*>(value); }
        __except (EXCEPTION_EXECUTE_HANDLER) { return fallback; }
    }

    [[nodiscard]] inline bool is_code(address value) noexcept {
        if (value < 0x10000) return false;
        MEMORY_BASIC_INFORMATION region{};
        if (!VirtualQuery(reinterpret_cast<LPCVOID>(value), &region, sizeof(region))) return false;
        if (region.State != MEM_COMMIT) return false;

        constexpr DWORD executable = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
        return (region.Protect & executable) != 0;
    }

#pragma endregion

#pragma region strings

    [[nodiscard]] inline bool is_printable_ascii(char value) noexcept { return value >= 0x20 && value < 0x7f; }

    [[nodiscard]] inline std::size_t copy_string(address value, char* buffer, std::size_t limit) noexcept {
        __try {
            const char* cursor = reinterpret_cast<const char*>(value);
            for (std::size_t i = 0; i < limit; ++i) {
                const char glyph = cursor[i];
                buffer[i] = glyph;
                if (!glyph) return i;
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { return detail::unterminated; }
        return detail::unterminated;
    }

    [[nodiscard]] inline std::string read_string(address value, std::size_t limit = 512) {
        if (!is_readable(value, 1)) return std::string{};
        if (limit > detail::string_ceiling) limit = detail::string_ceiling;

        char buffer[detail::string_ceiling];
        const std::size_t length = copy_string(value, buffer, limit);
        if (length == detail::unterminated) return std::string{};
        for (std::size_t i = 0; i < length; ++i)
            if (!is_printable_ascii(buffer[i]) && buffer[i] != '\t') return std::string{};

        return std::string(buffer, length);
    }

    [[nodiscard]] inline bool looks_like_identifier(const std::string& value) noexcept {
        if (value.empty() || value.size() > 512) return false;
        const char head = value.front();
        if (!(head == '_' || (head >= 'A' && head <= 'Z') || (head >= 'a' && head <= 'z'))) return false;
        for (char glyph : value)
            if (!is_printable_ascii(glyph)) return false;
        return true;
    }

#pragma endregion
}
