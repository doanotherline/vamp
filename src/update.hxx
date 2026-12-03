#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace update {
    namespace source2 {
#pragma region module and interface

        inline constexpr std::string_view module_name = "schemasystem.dll";

        inline constexpr std::array<std::string_view, 9> interfaces = {
            "SchemaSystem_001",
            "SchemaSystem_002",
            "SchemaSystem_003",
            "SchemaSystem_004",
            "SchemaSystem_005",
            "SchemaSystem_006",
            "SchemaSystem_007",
            "SchemaSystem_008",
            "SchemaSystem_009"
        };

#pragma endregion

#pragma region signatures, pattern then operand then adjust

        struct offset_signature {
            std::string_view pattern;
            std::ptrdiff_t operand = 0;
            std::ptrdiff_t adjust = 0;
        };

        inline constexpr std::array<offset_signature, 2> type_scope_signatures = { {
            { "48 81 C1 ? ? ? ? 48 8D 54 24 ? FF 15 ? ? ? ? 0F B7 44 24 ? B9 FF FF 00 00 66 3B C1 75 ? B8 FF FF FF FF 66 3B C1 74 ? 48 8B 8B", 0x2E, -8 },
            { "FF 15 ? ? ? ? 0F B7 44 24 ? B9 FF FF 00 00 66 3B C1 74 ? 8B ? 66 3B ? 75 ? ? 8B ? ? 8B ? FF 50 ? EB ? ? 8B", 0x2A, -8 }
        } };

        inline constexpr std::array<offset_signature, 1> declared_table_signatures = { {
            { "48 8B D9 8B FA 48 81 C1 ? ? ? ? E8 ? ? ? ? 48 85 C0 74 ? 48 8B 40 10", 0x8, 0 }
        } };

#pragma endregion

#pragma region fallback offsets, cs2 2026-11-24 and deadlock 2026-12-02

        inline constexpr std::ptrdiff_t type_scopes = 0x190;
        inline constexpr std::ptrdiff_t declared_classes = 0x560;
        inline constexpr std::ptrdiff_t declared_enums = 0x1DD0;

#pragma endregion

#pragma region probe search windows

        inline constexpr std::ptrdiff_t type_scope_window_from = 0x100;
        inline constexpr std::ptrdiff_t type_scope_window_to = 0x600;
        inline constexpr std::int32_t table_window_from = 0x100;
        inline constexpr std::int32_t table_window_to = 0x40000;

#pragma endregion
    }

    namespace source1 {
#pragma region module and interface

        inline constexpr std::string_view module_name = "client.dll";

        inline constexpr std::array<std::string_view, 21> interfaces = {
            "VClient030",
            "VClient029",
            "VClient028",
            "VClient027",
            "VClient026",
            "VClient025",
            "VClient024",
            "VClient023",
            "VClient022",
            "VClient021",
            "VClient020",
            "VClient019",
            "VClient018",
            "VClient017",
            "VClient016",
            "VClient015",
            "VClient014",
            "VClient013",
            "VClient012",
            "VClient011",
            "VClient010"
        };

#pragma endregion
    }
}
