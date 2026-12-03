#pragma once
#include <cstdint>
#include <string>
#include <string_view>

namespace app {
#pragma region engines

    enum class engine : std::uint8_t {
        unknown,
        source1,
        source2
    };

    [[nodiscard]] std::string_view engine_name(engine family);

#pragma endregion

#pragma region games

    struct known_game {
        std::string_view process;
        std::string_view root;
        engine family = engine::unknown;
    };

    inline constexpr known_game known_games[] = {
        { "cs2.exe", "cs2", engine::source2 },
        { "deadlock.exe", "deadlock", engine::source2 },
        { "tf_win64.exe", "tf2", engine::source1 },
        { "tf.exe", "tf2_32", engine::source1 },
        { "left4dead2.exe", "l4d2", engine::source1 }
    };

    struct game {
        std::string process;
        std::string root;
        engine family = engine::unknown;
    };

    [[nodiscard]] game detect_game();

#pragma endregion
}
