#include "typemap.hh"
#include <gen/ident.hh>
#include <unordered_map>

namespace gen {
    namespace detail {
        std::string trimmed(const std::string& value) {
            const std::size_t head = value.find_first_not_of(" \t");
            if (head == std::string::npos) return std::string{};
            const std::size_t tail = value.find_last_not_of(" \t");
            return value.substr(head, tail - head + 1);
        }

        std::string base_name(const std::string& value) {
            const std::size_t bracket = value.find('<');
            return trimmed(bracket == std::string::npos ? value : value.substr(0, bracket));
        }

        const char* builtin_spelling(model::builtin_type value) {
            switch (value) {
            case model::builtin_type::type_void: return "void";
            case model::builtin_type::type_char: return "char";
            case model::builtin_type::int8: return "std::int8_t";
            case model::builtin_type::uint8: return "std::uint8_t";
            case model::builtin_type::int16: return "std::int16_t";
            case model::builtin_type::uint16: return "std::uint16_t";
            case model::builtin_type::int32: return "std::int32_t";
            case model::builtin_type::uint32: return "std::uint32_t";
            case model::builtin_type::int64: return "std::int64_t";
            case model::builtin_type::uint64: return "std::uint64_t";
            case model::builtin_type::float32: return "float";
            case model::builtin_type::float64: return "double";
            case model::builtin_type::type_bool: return "bool";
            default: return "void";
            }
        }

        const char* bitfield_spelling(std::uint32_t bits) {
            if (bits == 1) return "bool";
            if (bits > 32) return "std::uint64_t";
            if (bits > 16) return "std::uint32_t";
            if (bits > 8) return "std::uint16_t";
            return "std::uint8_t";
        }

        spelling opaque_of(std::uint32_t width) { return spelling{ "opaque<" + hex_literal(width) + ">", false }; }

        std::uint32_t extent_after(const std::vector<model::field_desc>& fields, std::size_t index) {
            const model::field_desc& field = fields[index];
            for (std::size_t probe = index + 1; probe < fields.size(); ++probe)
                if (fields[probe].offset > field.offset) return static_cast<std::uint32_t>(fields[probe].offset - field.offset);
            return 0;
        }
    }

#pragma region measured sizes

    std::uint32_t size_table::lookup(const std::string& name, std::uint32_t fallback) const {
        const auto found = by_type.find(name);
        return found == by_type.end() ? fallback : found->second;
    }

    size_table measure(const model::snapshot& shot) {
        std::unordered_map<std::string, std::map<std::uint32_t, std::uint32_t>> tally;
        const type_mapper naming;
        for (const auto& [name, entry] : shot.classes) {
            for (std::size_t i = 0; i < entry.fields.size(); ++i) {
                const model::field_desc& field = entry.fields[i];
                if (field.is_bitfield() || field.type.category == model::type_category::none) continue;
                const std::uint32_t extent = detail::extent_after(entry.fields, i);
                if (!extent || extent > 0x10000) continue;
                const std::string key = naming.schema_spelling(field.type);
                if (!key.empty()) ++tally[key][extent];
            }
        }

        size_table out;
        for (const auto& [key, counts] : tally) {
            std::uint32_t best = 0;
            std::uint32_t best_hits = 0;
            for (const auto& [extent, hits] : counts)
                if (hits > best_hits || (hits == best_hits && extent < best)) { best = extent; best_hits = hits; }
            out.by_type[key] = best;
        }
        for (const auto& [name, entry] : shot.classes)
            if (entry.size) out.by_type[name] = entry.size;
        return out;
    }

#pragma endregion

#pragma region spelling

    const model::atomic_rule* type_mapper::rule_for(const std::string& name) const {
        if (!rules) return nullptr;
        for (const model::atomic_rule& rule : *rules)
            if (name == rule.schema_name) return &rule;
        return nullptr;
    }

    std::string type_mapper::schema_spelling(const model::type_node& node) const {
        if (node.category == model::type_category::ptr) return node.args.empty() ? std::string("void*") : schema_spelling(node.args.front()) + "*";
        if (node.category == model::type_category::bitfield) return "bitfield" + std::to_string(node.bit_count);
        if (node.category == model::type_category::fixed_array) return (node.args.empty() ? std::string("void") : schema_spelling(node.args.front())) + "[" + std::to_string(node.array_count) + "]";
        if (node.category != model::type_category::atomic) return node.name;

        const std::string head = detail::base_name(node.name);
        if (node.args.empty()) return head;
        std::string out = head + "<";
        for (std::size_t i = 0; i < node.args.size(); ++i) out += (i ? "," : "") + schema_spelling(node.args[i]);
        return out + ">";
    }

    spelling type_mapper::spell(const model::type_node& node, std::uint32_t extent) const {
        if (node.category == model::type_category::builtin) return spelling{ detail::builtin_spelling(node.builtin) };
        if (node.category == model::type_category::declared_class || node.category == model::type_category::declared_enum) return spelling{ sanitize(node.name) };
        if (node.category == model::type_category::bitfield) return spelling{ detail::bitfield_spelling(node.bit_count) };

        if (node.category == model::type_category::ptr) {
            if (node.args.empty()) return spelling{ "void*" };
            const spelling inner = spell(node.args.front());
            return spelling{ inner.text + "*", inner.is_modeled };
        }

        if (node.category == model::type_category::fixed_array) {
            if (node.args.empty()) return spelling{ "std::uint8_t" };
            return spell(node.args.front(), node.element_size);
        }

        if (node.category != model::type_category::atomic) return detail::opaque_of(extent ? extent : 8);

        const model::atomic_rule* rule = rule_for(detail::base_name(node.name));
        if (rule && rule->arity == 0) return spelling{ rule->cpp_name };
        if (rule && rule->arity > 0 && static_cast<int>(node.args.size()) >= rule->arity) {
            spelling out{ std::string(rule->cpp_name) + "<" };
            for (int i = 0; i < rule->arity; ++i) {
                const spelling inner = spell(node.args[static_cast<std::size_t>(i)]);
                out.text += (i ? ", " : "") + inner.text;
                out.is_modeled = out.is_modeled && inner.is_modeled;
            }
            out.text += ">";
            return out;
        }

        std::uint32_t width = sizes ? sizes->lookup(schema_spelling(node), 0) : 0;
        if (!width) width = extent;
        if (!width) width = 8;
        return detail::opaque_of(width);
    }

#pragma endregion
}
