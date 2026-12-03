#pragma once
#include <core/types.hh>
#include <string>

namespace core {
#pragma region model

    struct section_span {
        address begin = 0;
        address end = 0;

        [[nodiscard]] std::size_t size() const noexcept { return begin && end > begin ? static_cast<std::size_t>(end - begin) : 0; }
        [[nodiscard]] bool is_valid() const noexcept { return size() != 0; }
    };

    struct module_info {
        std::string name;
        address base = 0;
        std::size_t image_size = 0;
        section_span text;

        [[nodiscard]] bool is_valid() const noexcept { return base != 0 && text.is_valid(); }
    };

#pragma endregion

#pragma region lookup

    [[nodiscard]] module_info find_module(const char* name);
    [[nodiscard]] module_info module_of(address value);
    [[nodiscard]] address find_export(const module_info& module, const char* symbol);

#pragma endregion
}
