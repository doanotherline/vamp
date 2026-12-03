#pragma once
#include <model/model.hh>
#include <map>
#include <string>
#include <vector>

namespace gen {
#pragma region measured sizes

    struct size_table {
        std::map<std::string, std::uint32_t> by_type;

        [[nodiscard]] std::uint32_t lookup(const std::string& name, std::uint32_t fallback = 0) const;
    };

    [[nodiscard]] size_table measure(const model::snapshot& shot);

#pragma endregion

#pragma region spelling

    struct spelling {
        std::string text;
        bool is_modeled = true;
    };

    struct type_mapper {
        const size_table* sizes = nullptr;
        const std::vector<model::atomic_rule>* rules = nullptr;

        [[nodiscard]] spelling spell(const model::type_node& node, std::uint32_t extent = 0) const;
        [[nodiscard]] std::string schema_spelling(const model::type_node& node) const;
        [[nodiscard]] const model::atomic_rule* rule_for(const std::string& name) const;
    };

#pragma endregion
}
