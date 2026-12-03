#include "decode.hh"
#include <core/memory.hh>

namespace core {
#pragma region instruction decoding

    bool read_member_offset(address function, std::size_t window, std::int32_t& offset) {
        if (!function || !is_readable(function, window)) return false;

        for (std::size_t i = 0; i + 7 < window; ++i) {
            const address at = function + i;
            const byte rex = read<byte>(at);
            const byte opcode = read<byte>(at + 1);
            const byte operand = read<byte>(at + 2);
            if (rex == 0x48 && opcode == 0x81 && operand >= 0xC0 && operand <= 0xC7) { offset = read<std::int32_t>(at + 3, 0); return true; }
            if (rex == 0x48 && opcode == 0x83 && operand >= 0xC0 && operand <= 0xC7) { offset = read<std::int8_t>(at + 3); return true; }
            if ((rex == 0x48 || rex == 0x4C) && opcode == 0x8D && (operand & 0xC0) == 0x80) { offset = read<std::int32_t>(at + 3, 0); return true; }
        }
        return false;
    }

#pragma endregion
}
