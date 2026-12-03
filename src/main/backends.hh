#pragma once
#include <main/config.hh>
#include <main/games.hh>
#include <model/model.hh>

namespace app {
#pragma region backends

    [[nodiscard]] engine engine_in_process();
    [[nodiscard]] model::snapshot dump_for(const game& host, const settings& config);

#pragma endregion
}
