#include "games.hh"
#include <main/backends.hh>
#include <algorithm>
#include <cctype>
#include <windows.h>

namespace app {
    namespace detail {
        std::string lowered(std::string value) {
            std::transform(value.begin(), value.end(), value.begin(), [](unsigned char letter) { return static_cast<char>(std::tolower(letter)); });
            return value;
        }

        std::string process_name() {
            char path[MAX_PATH]{};
            const DWORD length = GetModuleFileNameA(nullptr, path, MAX_PATH);
            const std::string full(path, length);
            return lowered(full.substr(full.find_last_of("\\/") + 1));
        }

        std::string root_of(const std::string& process) {
            std::string out = process.substr(0, process.find('.'));
            std::replace_if(out.begin(), out.end(), [](unsigned char letter) { return !std::isalnum(letter); }, '_');
            return out.empty() ? std::string("game") : out;
        }
    }

#pragma region engines

    std::string_view engine_name(engine family) {
        switch (family) {
        case engine::source1: return "source 1";
        case engine::source2: return "source 2";
        case engine::unknown: return "unknown engine";
        }
        return "unknown engine";
    }

#pragma endregion

#pragma region games

    game detect_game() {
        game out;
        out.process = detail::process_name();
        for (const known_game& entry : known_games) {
            if (out.process != entry.process) continue;
            out.root = entry.root;
            out.family = entry.family;
            return out;
        }

        out.root = detail::root_of(out.process);
        out.family = engine_in_process();
        return out;
    }

#pragma endregion
}
