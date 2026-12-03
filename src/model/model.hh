#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace model {
#pragma region type vocabulary

    enum class type_category : std::uint8_t {
        builtin = 0,
        ptr = 1,
        bitfield = 2,
        fixed_array = 3,
        atomic = 4,
        declared_class = 5,
        declared_enum = 6,
        none = 7
    };

    enum class atomic_category : std::uint8_t {
        basic = 0,
        t = 1,
        collection_of_t = 2,
        tt = 3,
        i = 4,
        none = 5
    };

    enum class builtin_type : std::uint32_t {
        invalid = 0,
        type_void = 1,
        type_char = 2,
        int8 = 3,
        uint8 = 4,
        int16 = 5,
        uint16 = 6,
        int32 = 7,
        uint32 = 8,
        int64 = 9,
        uint64 = 10,
        float32 = 11,
        float64 = 12,
        type_bool = 13
    };

    inline constexpr std::uint32_t builtin_count = 14;

    struct type_node {
        type_category category = type_category::none;
        atomic_category atomic = atomic_category::none;
        builtin_type builtin = builtin_type::invalid;
        std::string name;
        std::uint32_t bit_count = 0;
        std::uint32_t array_count = 0;
        std::uint32_t element_size = 0;
        std::vector<type_node> args;
    };

#pragma endregion

#pragma region members

    struct metadata_entry {
        std::string name;
        std::string value;
    };

    struct field_desc {
        std::string name;
        type_node type;
        std::int32_t offset = 0;
        std::uint32_t bit_offset = 0;
        std::vector<metadata_entry> metadata;

        [[nodiscard]] bool is_bitfield() const noexcept { return type.category == type_category::bitfield; }
    };

    struct static_field_desc {
        std::string name;
        type_node type;
        std::string module;
        std::uintptr_t rva = 0;

        [[nodiscard]] bool is_located() const noexcept { return !module.empty() && rva != 0; }
    };

    struct class_desc {
        std::string name;
        std::string module;
        std::string scope;
        std::uint32_t size = 0;
        std::uint8_t alignment = 0;
        std::uint32_t flags = 0;
        std::string base;
        std::uint32_t base_offset = 0;
        std::vector<field_desc> fields;
        std::vector<static_field_desc> static_fields;
        std::vector<metadata_entry> metadata;

        [[nodiscard]] std::size_t weight() const noexcept { return fields.size() * 4 + static_fields.size() + (base.empty() ? 0u : 1u); }
    };

#pragma endregion

#pragma region enumerations

    struct enumerator_desc {
        std::string name;
        std::uint64_t value = 0;
    };

    struct enum_desc {
        std::string name;
        std::string module;
        std::string scope;
        std::uint8_t width = 4;
        std::vector<enumerator_desc> values;
        std::vector<metadata_entry> metadata;
    };

#pragma endregion

#pragma region engine runtime

    struct atomic_rule {
        const char* schema_name;
        const char* cpp_name;
        int arity;
    };

    struct live_constant {
        std::string type;
        std::string name;
        std::string value;
    };

    struct engine_runtime {
        std::string_view atomics;
        const std::vector<atomic_rule>* rules = nullptr;
        std::vector<live_constant> constants;
        std::string_view live_body;
    };

#pragma endregion

#pragma region snapshot

    struct scope_desc {
        std::string name;
        std::vector<std::string> classes;
        std::vector<std::string> enums;
    };

    struct snapshot {
        std::vector<scope_desc> scopes;
        std::map<std::string, class_desc> classes;
        std::map<std::string, enum_desc> enums;
        engine_runtime runtime;
        std::string layout;
        std::string evidence;
        std::size_t skipped = 0;
        std::size_t unlocated_statics = 0;
        bool has_statics = false;

        [[nodiscard]] std::size_t class_count() const noexcept { return classes.size(); }
        [[nodiscard]] std::size_t enum_count() const noexcept { return enums.size(); }

        [[nodiscard]] std::size_t field_count() const noexcept {
            std::size_t total = 0;
            for (const auto& [name, entry] : classes) total += entry.fields.size();
            return total;
        }
    };

#pragma endregion
}
