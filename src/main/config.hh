#pragma once
#include <gen/emit.hh>
#include <main/games.hh>
#include <cstdlib>
#include <string>
#include <windows.h>

namespace app {
#pragma region settings

    struct settings {
        std::string out_dir = "C:\\vamp";
        std::string root_namespace;
        bool is_wiping_output = true;
        std::uint32_t wait_ms = 120000;
        std::uint32_t settle_polls = 4;
        std::string extras_dir;

        [[nodiscard]] std::string root_for(const game& host) const { return root_namespace.empty() ? host.root : root_namespace; }
        [[nodiscard]] std::string folder_for(const game& host) const { return out_dir + "\\" + root_for(host); }
    };

#pragma endregion

#pragma region environment

    [[nodiscard]] inline std::string environment(const char* name) {
        char text[MAX_PATH]{};
        const DWORD length = GetEnvironmentVariableA(name, text, MAX_PATH);
        return length && length < MAX_PATH ? std::string(text, length) : std::string{};
    }

    [[nodiscard]] inline std::uint32_t number(const std::string& text) { return static_cast<std::uint32_t>(std::strtoul(text.c_str(), nullptr, 10)); }

    [[nodiscard]] inline settings read_settings() {
        settings out;
        const std::string out_dir = environment("VAMP_OUT");
        const std::string wait = environment("VAMP_WAIT");
        const std::string settle = environment("VAMP_SETTLE");

        if (!out_dir.empty()) out.out_dir = out_dir;
        out.root_namespace = environment("VAMP_NAMESPACE");
        if (environment("VAMP_KEEP") == "1") out.is_wiping_output = false;
        if (!wait.empty()) out.wait_ms = number(wait) * 1000u;
        if (!settle.empty()) out.settle_polls = number(settle);
        out.extras_dir = environment("VAMP_EXTRAS");
        return out;
    }

    [[nodiscard]] inline gen::emit_options emit_options_of(const settings& config, const game& host) {
        gen::emit_options out;
        out.out_dir = config.folder_for(host);
        out.root_namespace = config.root_for(host);
        out.is_wiping_output = config.is_wiping_output;
        out.extras_dir = config.extras_dir;
        return out;
    }

#pragma endregion
}
