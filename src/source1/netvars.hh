#pragma once
#include <core/module.hh>
#include <model/model.hh>
#include <source1/sdk.hh>
#include <update.hxx>
#include <string>
#include <string_view>
#include <vector>

namespace source1 {
#pragma region limits

    inline constexpr std::size_t list_ceiling = 8192;
    inline constexpr std::int32_t prop_ceiling = 4096;
    inline constexpr std::size_t vtable_span = 48;
    inline constexpr std::string_view home_scope = update::source1::module_name;

#pragma endregion

#pragma region discovery

    struct client_handle {
        void* client = nullptr;
        std::string interface_name;
        const ClientClass* head = nullptr;
        std::size_t getter_index = 0;

        [[nodiscard]] bool is_valid() const noexcept { return head != nullptr; }
    };

    [[nodiscard]] void* acquire_client(const core::module_info& module, std::string& interface_name);
    [[nodiscard]] const ClientClass* find_class_head(void* client, std::size_t& getter_index);
    [[nodiscard]] std::size_t class_population(const ClientClass* head);

#pragma endregion

#pragma region traversal

    [[nodiscard]] std::size_t int_width(const void* proxy);
    [[nodiscard]] model::snapshot collect(const client_handle& handle);

#pragma endregion
}
