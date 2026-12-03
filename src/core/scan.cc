#include "scan.hh"

namespace core {
    namespace detail {
        struct pattern_byte {
            byte value = 0;
            bool is_wildcard = false;
        };

        int hex_digit(char glyph) {
            if (glyph >= '0' && glyph <= '9') return glyph - '0';
            if (glyph >= 'A' && glyph <= 'F') return glyph - 'A' + 10;
            if (glyph >= 'a' && glyph <= 'f') return glyph - 'a' + 10;
            return -1;
        }

        std::vector<pattern_byte> parse(std::string_view pattern) {
            std::vector<pattern_byte> out;
            std::size_t i = 0;
            while (i < pattern.size()) {
                if (pattern[i] == ' ') { ++i; continue; }
                if (pattern[i] == '?') {
                    out.push_back(pattern_byte{ 0, true });
                    while (i < pattern.size() && pattern[i] == '?') ++i;
                    continue;
                }

                const int high = hex_digit(pattern[i]);
                const int low = i + 1 < pattern.size() ? hex_digit(pattern[i + 1]) : -1;
                if (high < 0 || low < 0) return std::vector<pattern_byte>{};
                out.push_back(pattern_byte{ static_cast<byte>(high * 16 + low), false });
                i += 2;
            }
            return out;
        }
    }

#pragma region pattern scanning

    std::vector<address> find_pattern(const section_span& region, std::string_view pattern) {
        std::vector<address> out;
        const std::vector<detail::pattern_byte> wanted = detail::parse(pattern);
        if (wanted.empty() || region.size() < wanted.size()) return out;

        const byte* data = reinterpret_cast<const byte*>(region.begin);
        const std::size_t last = region.size() - wanted.size();
        for (std::size_t i = 0; i <= last; ++i) {
            std::size_t matched = 0;
            while (matched < wanted.size() && (wanted[matched].is_wildcard || data[i + matched] == wanted[matched].value)) ++matched;
            if (matched == wanted.size()) out.push_back(region.begin + i);
        }
        return out;
    }

#pragma endregion
}
