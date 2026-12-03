#pragma once
#include <gen/typemap.hh>
#include <model/model.hh>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace gen {
#pragma region plans

    struct class_plan {
        const model::class_desc* source = nullptr;
        std::string type_name;
        std::string base_name;
    };

    struct enum_plan {
        const model::enum_desc* source = nullptr;
        std::string type_name;
        std::string underlying;
    };

    struct unresolved_type {
        std::string name;
        bool is_enum = false;
        std::uint32_t size = 0;
    };

    using class_plans = std::unordered_map<std::string, class_plan>;
    using enum_plans = std::unordered_map<std::string, enum_plan>;

#pragma endregion

#pragma region planning

    [[nodiscard]] class_plans plan_classes(const model::snapshot& shot);
    [[nodiscard]] enum_plans plan_enums(const model::snapshot& shot);
    [[nodiscard]] std::vector<const class_plan*> by_type_name(const class_plans& classes);
    [[nodiscard]] std::vector<const enum_plan*> by_type_name(const enum_plans& enums);
    [[nodiscard]] std::vector<const class_plan*> by_inheritance(const std::vector<const class_plan*>& ordered);
    [[nodiscard]] std::vector<unresolved_type> find_unresolved(const model::snapshot& shot, const size_table& sizes);

#pragma endregion

#pragma region naming

    [[nodiscard]] std::string underlying_for(std::uint8_t width);
    [[nodiscard]] std::string unique_member(const std::string& wanted, std::unordered_set<std::string>& taken);

#pragma endregion
}
