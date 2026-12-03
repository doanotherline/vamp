#include "headers.hh"
#include <gen/ident.hh>
#include <gen/runtime.hh>
#include <algorithm>
#include <unordered_set>

namespace gen {
    namespace detail {
        struct field_line {
            std::string accessor;
            std::string offset_value;
            std::string opaque_of;
            bool is_opaque = false;
        };

        std::uint64_t clamp_to_width(std::uint64_t value, std::uint8_t width) {
            if (width >= 8) return value;
            return value & ((static_cast<std::uint64_t>(1) << (width * 8)) - 1);
        }

        std::uint32_t slot_extent(const model::class_desc& entry, std::size_t index) {
            const model::field_desc& field = entry.fields[index];
            std::int64_t next = entry.size;
            for (std::size_t probe = index + 1; probe < entry.fields.size(); ++probe) {
                if (entry.fields[probe].offset <= field.offset) continue;
                next = entry.fields[probe].offset;
                break;
            }

            const std::int64_t extent = next - field.offset;
            if (extent <= 0 || extent > 0x10000) return 0;
            return static_cast<std::uint32_t>(extent);
        }

        std::string annotation_line(const model::metadata_entry& note) { return "{ \"" + escape_literal(note.name) + "\", \"" + escape_literal(note.value) + "\" },"; }

        bool has_field_metadata(const model::class_desc& entry) {
            for (const model::field_desc& field : entry.fields)
                if (!field.metadata.empty()) return true;
            return false;
        }

        std::string constant(std::string_view type, std::string_view name, std::uint64_t value) { return "inline constexpr " + std::string(type) + " " + std::string(name) + " = " + hex_literal(value) + ";"; }

        void open_file(writer& out, const std::vector<std::string>& includes, const std::string& space) {
            out.line("#pragma once");
            for (const std::string& path : includes) out.line("#include " + path);
            out.blank();
            out.open("namespace " + space + " {");
            out.blank();
        }

        field_line build_field(const type_mapper& mapper, const model::class_desc& entry, std::size_t index, const std::string& owner, std::unordered_set<std::string>& taken) {
            const model::field_desc& field = entry.fields[index];
            const std::string member = unique_member(sanitize(field.name), taken);
            const std::string name = escape_literal(field.name);
            const std::string qualified = "live::offset<live::key(schema_scope, schema_class_name, \"" + name + "\"), live::key(schema_class_name, \"" + name + "\")>(offset::" + owner + "::" + member + ")";
            field_line out;
            out.offset_value = hex_literal(static_cast<std::uint64_t>(field.offset));

            if (field.is_bitfield()) {
                const std::string value = mapper.spell(field.type).text;
                const std::string bits = std::to_string(field.type.bit_count ? field.type.bit_count : 1);
                out.accessor = "[[nodiscard]] bit_ref<" + value + ", " + bits + "> " + member + "() noexcept { return field_bits<" + value + ", " + bits + ">(this, " + qualified + ", " + std::to_string(field.bit_offset) + "); }";
                return out;
            }

            if (field.type.category == model::type_category::fixed_array) {
                const std::string count = std::to_string(field.type.array_count ? field.type.array_count : 1);
                const spelling element = mapper.spell(field.type.args.empty() ? model::type_node{} : field.type.args.front(), field.type.element_size);
                out.is_opaque = !element.is_modeled;
                if (out.is_opaque && !field.type.args.empty()) out.opaque_of = mapper.schema_spelling(field.type.args.front());
                out.accessor = "[[nodiscard]] array_ref<" + element.text + ", " + count + "> " + member + "() noexcept { return field_array<" + element.text + ", " + count + ">(this, " + qualified + "); }";
                return out;
            }

            const spelling value = mapper.spell(field.type, slot_extent(entry, index));
            out.is_opaque = !value.is_modeled;
            if (out.is_opaque) out.opaque_of = mapper.schema_spelling(field.type);
            out.accessor = "[[nodiscard]] " + value.text + "& " + member + "() noexcept { return field<" + value.text + ">(this, " + qualified + "); }";
            return out;
        }

        void write_fields(writer& out, const class_plan& plan, const type_mapper& mapper, std::unordered_set<std::string>& taken, emit_report& report, opaque_tally& opaque) {
            const model::class_desc& entry = *plan.source;
            for (std::size_t i = 0; i < entry.fields.size(); ++i) {
                const field_line line = build_field(mapper, entry, i, plan.type_name, taken);
                out.line(line.accessor + " // " + line.offset_value + (line.opaque_of.empty() ? std::string{} : " " + line.opaque_of));
                ++report.fields;
                if (!line.is_opaque) continue;
                ++report.opaque_fields;
                ++opaque[line.opaque_of.empty() ? std::string("<unnamed>") : line.opaque_of];
            }
        }

        void write_static_accessors(writer& out, const class_plan& plan, const type_mapper& mapper, std::unordered_set<std::string>& taken, emit_report& report) {
            std::unordered_set<std::string> static_taken;
            for (const model::static_field_desc& field : plan.source->static_fields) {
                const std::string member = unique_member(sanitize(field.name), static_taken);
                const std::string accessor = unique_member(member, taken);
                const std::string where = field.is_located() ? field.module + " " + hex_literal(field.rva) : std::string("unlocated");
                out.line("[[nodiscard]] static " + mapper.spell(field.type).text + "& " + accessor + "(void* module_base) noexcept { return static_field(module_base, statics::" + plan.type_name + "::" + member + "); } // " + where);
                ++report.static_fields;
                if (field.is_located()) ++report.located_statics;
            }
        }

        void write_class(writer& out, const class_plan& plan, const type_mapper& mapper, emit_report& report, opaque_tally& opaque) {
            const model::class_desc& entry = *plan.source;
            out.region(plan.type_name);
            out.open("struct " + plan.type_name + " : " + (plan.base_name.empty() ? std::string("schema_class") : plan.base_name) + " {");
            out.line("static constexpr std::string_view schema_class_name = \"" + escape_literal(entry.name) + "\";");
            out.line("static constexpr std::string_view schema_scope = \"" + escape_literal(entry.scope) + "\";");
            out.line("static constexpr std::size_t schema_size = " + hex_literal(entry.size) + ";");
            out.line("static constexpr std::size_t schema_align = " + hex_literal(entry.alignment) + ";");
            if (!entry.fields.empty()) out.blank();

            std::unordered_set<std::string> taken;
            write_fields(out, plan, mapper, taken, report, opaque);
            if (!entry.static_fields.empty()) {
                out.blank();
                write_static_accessors(out, plan, mapper, taken, report);
            }

            for (const model::field_desc& field : entry.fields) report.annotations += field.metadata.size();
            report.annotations += entry.metadata.size();
            ++report.classes;

            out.close("};");
            out.blank();
            out.end_region();
        }

        void write_stubs(writer& out, const std::vector<unresolved_type>& unresolved) {
            const bool has_stubs = std::any_of(unresolved.begin(), unresolved.end(), [](const unresolved_type& entry) { return !entry.is_enum; });
            if (!has_stubs) return;

            out.region("types the schema references but never declares");
            for (const unresolved_type& entry : unresolved) {
                if (entry.is_enum) continue;
                out.open("struct " + entry.name + " : schema_class {");
                out.line("static constexpr std::string_view schema_class_name = \"" + entry.name + "\";");
                out.line("static constexpr std::string_view schema_scope = \"\";");
                out.line("static constexpr std::size_t schema_size = " + hex_literal(entry.size ? entry.size : 1) + ";");
                out.close("};");
                out.blank();
            }
            out.end_region();
        }

        void write_statics(writer& out, const type_mapper& mapper, const class_order& ordered) {
            const bool has_statics = std::any_of(ordered.begin(), ordered.end(), [](const class_plan* plan) { return !plan->source->static_fields.empty(); });
            if (!has_statics) return;

            out.region("static field slots");
            out.open("namespace statics {");
            for (const class_plan* plan : ordered) {
                if (plan->source->static_fields.empty()) continue;
                out.open("namespace " + plan->type_name + " {");
                std::unordered_set<std::string> taken;
                for (const model::static_field_desc& entry : plan->source->static_fields)
                    out.line("inline constexpr static_slot<" + mapper.spell(entry.type).text + "> " + unique_member(sanitize(entry.name), taken) + " = { \"" + escape_literal(entry.module) + "\", " + hex_literal(entry.rva) + " };");
                out.close();
            }
            out.close();
            out.blank();
            out.end_region();
        }

        void write_atomic_checks(writer& out, const size_table& sizes, const type_mapper& mapper) {
            std::map<std::string, std::uint32_t> narrowest;
            for (const auto& [key, measured] : sizes.by_type) {
                const std::string head = key.substr(0, key.find('<'));
                if (!mapper.rule_for(head)) continue;
                if (key != head && key.back() != '>') continue;
                const auto slot = narrowest.find(head);
                if (slot == narrowest.end() || measured < slot->second) narrowest[head] = measured;
            }

            out.region("every modeled atomic must fit the smallest slot the schema gave it");
            for (const auto& [head, measured] : narrowest) {
                if (!measured) continue;
                const model::atomic_rule* rule = mapper.rule_for(head);
                const std::string spelled = rule->arity ? std::string(rule->cpp_name) + "<std::int32_t>" : std::string(rule->cpp_name);
                out.line("static_assert(sizeof(" + spelled + ") <= " + hex_literal(measured) + ", \"" + head + " is wider than the schema slot it lives in\");");
            }
            out.blank();
            out.end_region();
        }

        void write_constants(writer& out, const std::vector<model::live_constant>& constants) {
            out.region("engine layout seen at dump time");
            for (const model::live_constant& entry : constants) out.line("inline constexpr " + entry.type + " " + entry.name + " = " + entry.value + ";");
            out.blank();
            out.end_region();
        }
    }

#pragma region sdk files

    writer entry_file(const std::string& root, const model::snapshot& shot, const std::string& when, const std::vector<std::string>& extras) {
        std::vector<std::string> includes;
        for (const char* part : { "runtime.hh", "enums.hh", "offsets.hh", "classes.hh" }) includes.push_back("\"" + root + "/" + part + "\"");
        for (const std::string& extra : extras) includes.push_back("\"" + root + "/extras/" + extra + "\"");

        writer out;
        detail::open_file(out, includes, root);

        out.region("attach");
        out.line("inline std::size_t attach() noexcept { return live::attach(); }");
        out.line("inline std::size_t attach(void* system) noexcept { return live::attach(system); }");
        out.line("[[nodiscard]] inline bool is_attached() noexcept { return live::is_attached(); }");
        out.line("template <class T> [[nodiscard]] inline std::size_t size_of() noexcept { return live::size_of<T>(); }");
        out.blank();
        out.end_region();

        out.region("dump stamp");
        out.open("namespace meta {");
        out.line("inline constexpr std::string_view generated_at = \"" + when + "\";");
        out.line("inline constexpr std::size_t class_count = " + std::to_string(shot.class_count()) + ";");
        out.line("inline constexpr std::size_t enum_count = " + std::to_string(shot.enum_count()) + ";");
        out.line("inline constexpr std::size_t field_count = " + std::to_string(shot.field_count()) + ";");
        out.open("inline constexpr std::string_view scopes[] = {");
        for (const model::scope_desc& scope : shot.scopes) out.line("\"" + escape_literal(scope.name) + "\",");
        out.close("};");
        out.close();
        out.blank();
        out.end_region();

        out.close();
        return out;
    }

    writer runtime_file(const std::string& root, const model::engine_runtime& engine, const size_table& sizes, const type_mapper& mapper) {
        writer out;
        out.line("#pragma once");
        out.raw(runtime::includes);
        out.blank();
        out.open("namespace " + root + " {");
        out.blank();
        out.raw(runtime::prelude);
        out.raw(engine.atomics);

        out.open("namespace live {");
        detail::write_constants(out, engine.constants);
        out.raw(engine.live_body);
        out.close();
        out.blank();

        detail::write_atomic_checks(out, sizes, mapper);
        out.close();
        return out;
    }

    writer enums_file(const std::string& root, const enum_plans& enums, const std::vector<unresolved_type>& unresolved) {
        writer out;
        detail::open_file(out, { "<cstdint>" }, root);

        for (const enum_plan* plan : by_type_name(enums)) {
            out.region(plan->type_name);
            out.open("enum class " + plan->type_name + " : " + plan->underlying + " {");
            std::unordered_set<std::string> taken;
            for (const model::enumerator_desc& value : plan->source->values)
                out.line(unique_member(sanitize(value.name), taken) + " = " + hex_literal(detail::clamp_to_width(value.value, plan->source->width)) + ",");
            out.close("};");
            out.blank();
            out.end_region();
        }

        for (const unresolved_type& entry : unresolved) {
            if (!entry.is_enum) continue;
            out.region(entry.name);
            out.line("enum class " + entry.name + " : " + underlying_for(static_cast<std::uint8_t>(entry.size ? entry.size : 4)) + " {};");
            out.blank();
            out.end_region();
        }

        out.close();
        return out;
    }

    writer offsets_file(const std::string& root, const class_order& ordered) {
        writer out;
        detail::open_file(out, { "<cstddef>" }, root + "::offset");

        for (const class_plan* plan : ordered) {
            out.region(plan->type_name);
            out.open("namespace " + plan->type_name + " {");
            out.line(detail::constant("std::size_t", "schema_size", plan->source->size));
            std::unordered_set<std::string> taken;
            for (const model::field_desc& field : plan->source->fields)
                out.line(detail::constant("std::ptrdiff_t", unique_member(sanitize(field.name), taken), static_cast<std::uint64_t>(field.offset)));
            out.close();
            out.blank();
            out.end_region();
        }

        out.close();
        return out;
    }

    writer classes_file(const std::string& root, const class_order& ordered, const std::vector<unresolved_type>& unresolved, const type_mapper& mapper, emit_report& report, opaque_tally& opaque) {
        writer out;
        detail::open_file(out, { "\"runtime.hh\"", "\"enums.hh\"", "\"offsets.hh\"" }, root);

        out.region("declarations");
        std::unordered_set<std::string> declared;
        for (const class_plan* plan : ordered)
            if (declared.insert(plan->type_name).second) out.line("struct " + plan->type_name + ";");
        out.blank();
        out.end_region();

        detail::write_stubs(out, unresolved);
        detail::write_statics(out, mapper, ordered);
        for (const class_plan* plan : by_inheritance(ordered)) detail::write_class(out, *plan, mapper, report, opaque);

        out.close();
        return out;
    }

    writer metadata_file(const std::string& root, const class_order& ordered) {
        writer out;
        detail::open_file(out, { "\"runtime.hh\"" }, root + "::metadata");

        for (const class_plan* plan : ordered) {
            const model::class_desc& entry = *plan->source;
            const bool has_field_notes = detail::has_field_metadata(entry);
            if (entry.metadata.empty() && !has_field_notes) continue;

            out.region(plan->type_name);
            out.open("namespace " + plan->type_name + " {");
            if (!entry.metadata.empty()) {
                out.open("inline constexpr annotation klass[] = {");
                for (const model::metadata_entry& note : entry.metadata) out.line(detail::annotation_line(note));
                out.close("};");
            }
            if (has_field_notes) {
                if (!entry.metadata.empty()) out.blank();
                out.open("namespace fields {");
                std::unordered_set<std::string> taken;
                for (const model::field_desc& field : entry.fields) {
                    const std::string member = unique_member(sanitize(field.name), taken);
                    if (field.metadata.empty()) continue;
                    out.open("inline constexpr annotation " + member + "[] = {");
                    for (const model::metadata_entry& note : field.metadata) out.line(detail::annotation_line(note));
                    out.close("};");
                }
                out.close();
            }
            out.close();
            out.blank();
            out.end_region();
        }

        out.close();
        return out;
    }

#pragma endregion
}
