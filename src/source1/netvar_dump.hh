#pragma once
#include <model/model.hh>
#include <source1/netvars.hh>
#include <cstdint>
#include <string>

namespace source1 {
#pragma region dump

    struct wait_options {
        std::uint32_t timeout_ms = 120000;
        std::uint32_t poll_ms = 500;
    };

    [[nodiscard]] bool is_present();
    [[nodiscard]] client_handle wait_for_client(const wait_options& options, std::uint32_t& waited_ms, std::string& stuck_at);
    [[nodiscard]] model::snapshot dump(const wait_options& options);
    [[nodiscard]] std::string evidence(const client_handle& handle, const model::snapshot& shot);

#pragma endregion
}
