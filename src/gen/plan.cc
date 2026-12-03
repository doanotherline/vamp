#include "plan.hh"
#include <gen/ident.hh>
#include <algorithm>
#include <map>
#include <set>

namespace gen {
    namespace detail {
        const std::set<std::string>& reserved_members() {
            static const std::set<std::string> names = { "schema_class", "schema_size", "schema_align", "schema_scope", "schema_module", "as", "raw" };
            return names;
        }

        void place(const class_plan* plan, const std::unordered_map<std::string, const class_plan*>& named, std::unordered_set<std::string>& placed, std::vector<const class_plan*>& out) {
            if (!placed.insert(plan->type_name).second) return;
            const auto base = named.find(plan->base_name);
            if (base != named.end()) place(base->second, named, placed, out);
            out.push_back(plan);
        }

        void gather_references(const model::type_node& node, std::vector<std::pair<std::string, bool>>& out) {
            if (node.category == model::type_category::declared_class) out.emplace_back(node.name, false);
            else if (node.category == model::type_category::declared_enum) out.emplace_back(node.name, true);
            for (const model::type_node& arg : node.args) gather_references(arg, out);
        }
    }

#pragma region planning

    class_plans plan_classes(const model::snapshot& shot) {
        class_plans out;
        for (const auto& [name, entry] : shot.classes) {
            class_plan plan;
            plan.source = &entry;
            plan.type_name = sanitize(name);
            out.emplace(name, std::move(plan));
        }

        for (auto& [name, plan] : out) {
            if (plan.source->base.empty()) continue;
            const auto base = out.find(plan.source->base);
            if (base == out.end()) continue;
            plan.base_name = base->second.type_name;
        }
        return out;
    }

    enum_plans plan_enums(const model::snapshot& shot) {
        enum_plans out;
        for (const auto& [name, entry] : shot.enums) {
            enum_plan plan;
            plan.source = &entry;
            plan.type_name = sanitize(name);
            plan.underlying = underlying_for(entry.width);
            out.emplace(name, std::move(plan));
        }
        return out;
    }

    std::vector<const class_plan*> by_type_name(const class_plans& classes) {
        std::vector<const class_plan*> out;
        out.reserve(classes.size());
        for (const auto& [name, plan] : classes) out.push_back(&plan);
        std::sort(out.begin(), out.end(), [](const class_plan* a, const class_plan* b) { return a->type_name < b->type_name; });
        return out;
    }

    std::vector<const enum_plan*> by_type_name(const enum_plans& enums) {
        std::vector<const enum_plan*> out;
        out.reserve(enums.size());
        for (const auto& [name, plan] : enums) out.push_back(&plan);
        std::sort(out.begin(), out.end(), [](const enum_plan* a, const enum_plan* b) { return a->type_name < b->type_name; });
        return out;
    }

    std::vector<const class_plan*> by_inheritance(const std::vector<const class_plan*>& ordered) {
        std::unordered_map<std::string, const class_plan*> named;
        for (const class_plan* plan : ordered) named.emplace(plan->type_name, plan);

        std::vector<const class_plan*> out;
        out.reserve(ordered.size());
        std::unordered_set<std::string> placed;
        for (const class_plan* plan : ordered) detail::place(plan, named, placed, out);
        return out;
    }

    std::vector<unresolved_type> find_unresolved(const model::snapshot& shot, const size_table& sizes) {
        std::vector<std::pair<std::string, bool>> referenced;
        for (const auto& [name, entry] : shot.classes) {
            if (!entry.base.empty()) referenced.emplace_back(entry.base, false);
            for (const model::field_desc& field : entry.fields) detail::gather_references(field.type, referenced);
            for (const model::static_field_desc& field : entry.static_fields) detail::gather_references(field.type, referenced);
        }

        std::map<std::string, unresolved_type> missing;
        for (const auto& [name, is_enum] : referenced) {
            if (name.empty() || shot.classes.count(name) || shot.enums.count(name)) continue;
            unresolved_type& slot = missing[name];
            if (slot.name.empty()) { slot.name = sanitize(name); slot.size = sizes.lookup(name, 0); }
            slot.is_enum = slot.is_enum || is_enum;
        }

        std::vector<unresolved_type> out;
        out.reserve(missing.size());
        for (auto& [name, slot] : missing) out.push_back(std::move(slot));
        return out;
    }

#pragma endregion

#pragma region naming

    std::string underlying_for(std::uint8_t width) {
        if (width == 1) return "std::uint8_t";
        if (width == 2) return "std::uint16_t";
        if (width == 8) return "std::uint64_t";
        return "std::uint32_t";
    }

    std::string unique_member(const std::string& wanted, std::unordered_set<std::string>& taken) {
        std::string candidate = wanted;
        if (detail::reserved_members().count(candidate)) candidate += "_";
        std::size_t attempt = 1;
        while (!taken.insert(candidate).second) candidate = wanted + "_" + std::to_string(++attempt);
        return candidate;
    }

#pragma endregion
}
