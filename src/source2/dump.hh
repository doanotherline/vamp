#pragma once
#include <model/model.hh>
#include <source2/walk.hh>

namespace source2 {
#pragma region dump

    [[nodiscard]] bool is_present();
    [[nodiscard]] model::snapshot dump(const wait_options& options);
    [[nodiscard]] std::string evidence(const schema_handle& handle);

#pragma endregion
}
