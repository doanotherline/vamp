#pragma once
#include <source2/layout.hh>
#include <model/model.hh>

namespace source2 {
#pragma region readiness

    struct wait_options {
        std::uint32_t timeout_ms = 120000;
        std::uint32_t poll_ms = 500;
        std::uint32_t settle_polls = 4;
    };

    struct wait_result {
        schema_handle handle;
        std::size_t population = 0;
        std::uint32_t waited_ms = 0;
        bool is_settled = false;

        [[nodiscard]] bool is_valid() const noexcept { return handle.is_valid() && population > 0; }
    };

    [[nodiscard]] wait_result wait_for_schema(const wait_options& options = wait_options{});
    [[nodiscard]] std::size_t binding_population(const schema_handle& handle);

#pragma endregion

#pragma region static field discovery

    bool probe_static_fields(schema_handle& handle);
    [[nodiscard]] std::vector<CSchemaClassInfo*> sample_class_bindings(const schema_handle& handle, std::size_t limit);

#pragma endregion

#pragma region traversal

    [[nodiscard]] model::snapshot collect(schema_handle& handle);
    [[nodiscard]] model::type_node read_type(const CSchemaType* type, std::size_t depth = 0);
    [[nodiscard]] std::vector<void*> hash_values(const CUtlTSHash* table);

#pragma endregion
}
