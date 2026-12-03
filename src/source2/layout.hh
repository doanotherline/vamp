#pragma once
#include <core/module.hh>
#include <source2/sdk.hh>
#include <update.hxx>
#include <string>
#include <vector>

namespace source2 {
#pragma region resolved offsets

    struct static_field_candidate {
        std::ptrdiff_t count_offset = 0;
        std::size_t count_width = 2;
        std::ptrdiff_t array_offset = 0;
        std::size_t stride = 0;
        std::size_t carrying = 0;
        std::size_t confirmed = 0;
        std::size_t rejected = 0;

        [[nodiscard]] std::string describe() const;
    };

    struct static_field_layout {
        std::ptrdiff_t count_offset = 0;
        std::size_t count_width = 2;
        std::ptrdiff_t array_offset = 0;
        std::size_t stride = 0;
        std::size_t confirmations = 0;
        bool is_found = false;
        std::vector<static_field_candidate> board;

        [[nodiscard]] std::string describe() const;
    };

    enum class offset_origin : std::uint8_t {
        baked,
        probed,
        signature
    };

    struct layout_offsets {
        std::ptrdiff_t type_scopes = update::source2::type_scopes;
        std::ptrdiff_t declared_classes = update::source2::declared_classes;
        std::ptrdiff_t declared_enums = update::source2::declared_enums;
        offset_origin type_scopes_origin = offset_origin::baked;
        offset_origin declared_classes_origin = offset_origin::baked;
        offset_origin declared_enums_origin = offset_origin::baked;
        static_field_layout statics;
        bool is_statics_probed = false;
    };

    struct schema_handle {
        void* system = nullptr;
        core::module_info module;
        layout_offsets offsets;

        [[nodiscard]] bool is_valid() const noexcept { return system != nullptr; }
    };

#pragma endregion

#pragma region resolution

    [[nodiscard]] void* acquire_system(const core::module_info& module);
    bool resolve_offsets(schema_handle& handle);
    [[nodiscard]] std::string describe(const layout_offsets& offsets);

#pragma endregion

#pragma region reachable views

    [[nodiscard]] std::vector<CSchemaSystemTypeScope*> type_scopes(const schema_handle& handle);
    [[nodiscard]] CUtlTSHash* declared_classes_of(const schema_handle& handle, CSchemaSystemTypeScope* scope);
    [[nodiscard]] CUtlTSHash* declared_enums_of(const schema_handle& handle, CSchemaSystemTypeScope* scope);

#pragma endregion
}
