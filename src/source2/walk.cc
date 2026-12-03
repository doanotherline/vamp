#include "walk.hh"
#include <core/log.hh>
#include <source2/reading.hh>
#include <source2/runtime.hh>
#include <algorithm>
#include <unordered_set>

namespace source2 {
    namespace detail {
        inline constexpr std::size_t type_depth_ceiling = 8;

        const CSchemaType* type_at(const CSchemaType* type, std::ptrdiff_t delta) {
            if (!type) return nullptr;
            const CSchemaType* nested = core::read<CSchemaType*>(core::addr_of(type) + delta);
            return is_plausible_type(nested) ? nested : nullptr;
        }

        std::string network_string(const void* payload) {
            if (!core::is_readable(core::addr_of(payload), sizeof(void*))) return std::string{};
            const std::string value = text_at(core::read<const char*>(core::addr_of(payload)));
            if (value.size() > 256) return std::string{};
            return value;
        }

        std::vector<model::metadata_entry> read_metadata(const CSchemaMetadataEntryData* entries, std::size_t count) {
            std::vector<model::metadata_entry> out;
            if (!entries || !count || count > 256) return out;
            if (!core::is_readable(core::addr_of(entries), sizeof(CSchemaMetadataEntryData) * count)) return out;

            out.reserve(count);
            for (std::size_t i = 0; i < count; ++i) {
                model::metadata_entry entry;
                entry.name = text_at(entries[i].m_pszName);
                if (entry.name.empty()) continue;
                entry.value = network_string(entries[i].m_pData);
                out.push_back(std::move(entry));
            }
            return out;
        }

        std::string owning_module(const void* binding) {
            const core::module_info home = core::module_of(core::addr_of(binding));
            return home.is_valid() ? home.name : std::string{};
        }

        void read_base(const CSchemaClassInfo* binding, model::class_desc& out) {
            if (!binding->m_nBaseClassCount) return;
            if (!core::is_readable(core::addr_of(binding->m_pBaseClasses), sizeof(CSchemaBaseClassInfoData))) return;
            const CSchemaBaseClassInfoData& primary = binding->m_pBaseClasses[0];
            if (!core::is_readable(core::addr_of(primary.m_pClass), sizeof(CSchemaClassInfo))) return;

            out.base = text_at(primary.m_pClass->m_pszName);
            out.base_offset = primary.m_nOffset;
        }

        void read_fields(const CSchemaClassInfo* binding, model::class_desc& out) {
            const std::uint16_t count = binding->m_nFieldCount;
            if (!count || !core::is_readable(core::addr_of(binding->m_pFields), sizeof(CSchemaClassFieldData) * count)) return;

            out.fields.reserve(count);
            std::int32_t bit_anchor = -1;
            std::uint32_t running_bits = 0;
            for (std::uint16_t i = 0; i < count; ++i) {
                const CSchemaClassFieldData& raw = binding->m_pFields[i];
                model::field_desc field;
                field.name = text_at(raw.m_pszName);
                if (field.name.empty()) continue;

                field.offset = raw.m_nSingleInheritanceOffset;
                field.type = read_type(raw.m_pType);
                field.metadata = read_metadata(raw.m_pStaticMetadata, raw.m_nStaticMetadataCount);
                if (field.is_bitfield()) {
                    if (field.offset != bit_anchor) { bit_anchor = field.offset; running_bits = 0; }
                    field.bit_offset = running_bits;
                    running_bits += field.type.bit_count;
                } else {
                    bit_anchor = -1;
                    running_bits = 0;
                }
                out.fields.push_back(std::move(field));
            }
        }

        void read_statics(const CSchemaClassInfo* binding, const static_field_layout& statics, model::class_desc& out) {
            if (!statics.is_found) return;
            const core::address at = core::addr_of(binding);
            const std::uint32_t total = read_count(at, statics.count_offset, statics.count_width);
            const core::address array = core::read<core::address>(at + statics.array_offset);
            if (!total || total > 0x400 || !core::is_readable(array, statics.stride * total)) return;

            out.static_fields.reserve(total);
            for (std::uint32_t i = 0; i < total; ++i) {
                const core::address slot = array + i * statics.stride;
                model::static_field_desc entry;
                entry.name = core::read_string(core::read<core::address>(slot));
                if (entry.name.empty()) continue;

                entry.type = read_type(core::read<CSchemaType*>(slot + 0x08));
                const core::address instance = core::read<core::address>(slot + 0x10);
                const core::module_info home = core::module_of(instance);
                if (home.is_valid()) { entry.module = home.name; entry.rva = instance - home.base; }
                out.static_fields.push_back(std::move(entry));
            }
        }

        model::class_desc read_class(const CSchemaClassInfo* binding, const std::string& scope, const static_field_layout& statics) {
            model::class_desc out;
            out.name = text_at(binding->m_pszName);
            out.module = owning_module(binding);
            out.scope = scope;
            out.size = binding->m_nSize;
            out.alignment = binding->m_nAlignment == 0xff ? 0 : binding->m_nAlignment;
            out.flags = binding->m_nFlags;
            out.metadata = read_metadata(binding->m_pStaticMetadata, binding->m_nStaticMetadataCount);
            read_base(binding, out);
            read_fields(binding, out);
            read_statics(binding, statics, out);
            return out;
        }

        std::uint8_t width_for(std::uint64_t widest) {
            if (widest <= 0xffull) return 1;
            if (widest <= 0xffffull) return 2;
            if (widest <= 0xffffffffull) return 4;
            return 8;
        }

        model::enum_desc read_enum(const CSchemaEnumInfo* binding, const std::string& scope) {
            model::enum_desc out;
            out.name = text_at(binding->m_pszName);
            out.module = owning_module(binding);
            out.scope = scope;
            out.metadata = read_metadata(binding->m_pStaticMetadata, binding->m_nStaticMetadataCount);
            const std::uint8_t declared = binding->m_nAlignment;
            const std::uint16_t count = binding->m_nEnumeratorCount;
            if (!count || !core::is_readable(core::addr_of(binding->m_pEnumerators), sizeof(CSchemaEnumeratorInfoData) * count)) return out;

            out.values.reserve(count);
            std::uint64_t widest = 0;
            for (std::uint16_t i = 0; i < count; ++i) {
                const CSchemaEnumeratorInfoData& raw = binding->m_pEnumerators[i];
                model::enumerator_desc entry;
                entry.name = text_at(raw.m_pszName);
                if (entry.name.empty()) continue;
                entry.value = raw.m_nValue;
                if (entry.value > widest) widest = entry.value;
                out.values.push_back(std::move(entry));
            }

            const std::uint8_t needed = width_for(widest);
            const bool is_declared_width = declared == 1 || declared == 2 || declared == 4 || declared == 8;
            out.width = is_declared_width && declared >= needed ? declared : needed;
            return out;
        }

        void sort_unique(std::vector<std::string>& values) {
            std::sort(values.begin(), values.end());
            values.erase(std::unique(values.begin(), values.end()), values.end());
        }

        std::vector<CSchemaSystemTypeScope*> walk_order(const schema_handle& handle) {
            std::vector<CSchemaSystemTypeScope*> out;
            std::unordered_set<void*> visited;
            for (CSchemaSystemTypeScope* scope : type_scopes(handle))
                if (scope && visited.insert(scope).second) out.push_back(scope);

            for (std::size_t i = 0, planted = out.size(); i < planted; ++i) {
                CSchemaSystemTypeScope* shared = core::read<CSchemaSystemTypeScope*>(core::addr_of(out[i]) + scope_global);
                if (!is_scope_readable(shared)) continue;
                if (core::read_string(core::addr_of(shared) + scope_name, scope_name_capacity).empty()) continue;
                if (visited.insert(shared).second) out.push_back(shared);
            }
            return out;
        }

        model::scope_desc read_scope(const schema_handle& handle, CSchemaSystemTypeScope* scope, model::snapshot& shot) {
            model::scope_desc out;
            out.name = core::read_string(core::addr_of(scope) + scope_name, scope_name_capacity);
            if (out.name.empty()) out.name = "scope_" + core::hex(core::addr_of(scope));

            for (void* binding : hash_values(declared_classes_of(handle, scope))) {
                if (!core::is_readable(core::addr_of(binding), sizeof(CSchemaClassInfo))) { ++shot.skipped; continue; }
                model::class_desc entry = read_class(static_cast<const CSchemaClassInfo*>(binding), out.name, handle.offsets.statics);
                if (entry.name.empty()) { ++shot.skipped; continue; }

                out.classes.push_back(entry.name);
                auto existing = shot.classes.find(entry.name);
                if (existing == shot.classes.end()) shot.classes.emplace(entry.name, std::move(entry));
                else if (entry.weight() > existing->second.weight()) existing->second = std::move(entry);
            }

            for (void* binding : hash_values(declared_enums_of(handle, scope))) {
                if (!core::is_readable(core::addr_of(binding), sizeof(CSchemaEnumInfo))) { ++shot.skipped; continue; }
                model::enum_desc entry = read_enum(static_cast<const CSchemaEnumInfo*>(binding), out.name);
                if (entry.name.empty()) { ++shot.skipped; continue; }

                out.enums.push_back(entry.name);
                auto existing = shot.enums.find(entry.name);
                if (existing == shot.enums.end()) shot.enums.emplace(entry.name, std::move(entry));
                else if (entry.values.size() > existing->second.values.size()) existing->second = std::move(entry);
            }

            sort_unique(out.classes);
            sort_unique(out.enums);
            return out;
        }
    }

#pragma region hash walking

    std::vector<void*> hash_values(const CUtlTSHash* table) {
        std::vector<void*> out;
        if (!core::is_readable(core::addr_of(table), sizeof(CUtlTSHash))) return out;

        std::unordered_set<void*> seen;
        for (const tshash_bucket& bucket : table->m_aBuckets) {
            for (tshash_entry* head : { bucket.m_pFirstUncommitted, bucket.m_pFirst }) {
                std::size_t hops = 0;
                for (tshash_entry* cursor = head; cursor && hops < chain_ceiling; ++hops) {
                    if (!core::is_readable(core::addr_of(cursor), sizeof(tshash_entry))) break;
                    if (cursor->m_pData && seen.insert(cursor->m_pData).second) out.push_back(cursor->m_pData);
                    cursor = cursor->m_pNext;
                }
            }
        }
        return out;
    }

#pragma endregion

#pragma region type reading

    model::type_node read_type(const CSchemaType* type, std::size_t depth) {
        model::type_node node;
        if (depth > detail::type_depth_ceiling) return node;
        if (!core::is_readable(core::addr_of(type), sizeof(CSchemaType))) return node;

        const core::address at = core::addr_of(type);
        node.category = type->category();
        node.atomic = type->atomic();
        node.name = text_at(type->m_pszName);

        if (node.category == model::type_category::builtin) {
            const std::uint32_t builtin = core::read<std::uint32_t>(at + type_payload, 0);
            if (builtin < model::builtin_count) node.builtin = static_cast<model::builtin_type>(builtin);
            return node;
        }
        if (node.category == model::type_category::bitfield) {
            node.bit_count = core::read<std::uint32_t>(at + type_payload, 0);
            return node;
        }
        if (node.category == model::type_category::ptr) {
            if (const CSchemaType* inner = detail::type_at(type, type_payload)) node.args.push_back(read_type(inner, depth + 1));
            return node;
        }
        if (node.category == model::type_category::fixed_array) {
            node.array_count = core::read<std::uint32_t>(at + type_payload, 0);
            node.element_size = core::read<std::uint16_t>(at + type_array_element_size, 0);
            if (const CSchemaType* inner = detail::type_at(type, type_array_element_type)) node.args.push_back(read_type(inner, depth + 1));
            return node;
        }
        if (node.category == model::type_category::atomic) {
            if (const CSchemaType* first = detail::type_at(type, type_template_first)) node.args.push_back(read_type(first, depth + 1));
            if (node.atomic != model::atomic_category::tt) return node;
            if (const CSchemaType* second = detail::type_at(type, type_template_second)) node.args.push_back(read_type(second, depth + 1));
        }
        return node;
    }

#pragma endregion

#pragma region collection

    model::snapshot collect(schema_handle& handle) {
        model::snapshot out;
        if (!handle.offsets.is_statics_probed) probe_static_fields(handle);

        const std::vector<CSchemaSystemTypeScope*> order = detail::walk_order(handle);
        for (std::size_t i = 0; i < order.size(); ++i) {
            if (!is_scope_readable(order[i])) { ++out.skipped; continue; }
            model::scope_desc described = detail::read_scope(handle, order[i], out);
            core::logger::debug("[ walk ] scope " + std::to_string(i + 1) + "/" + std::to_string(order.size()) + " " + described.name);
            out.scopes.push_back(std::move(described));
        }

        std::sort(out.scopes.begin(), out.scopes.end(), [](const model::scope_desc& a, const model::scope_desc& b) { return a.name < b.name; });
        out.has_statics = handle.offsets.statics.is_found;
        out.layout = describe(handle.offsets);
        out.runtime = engine_runtime(handle.offsets);
        for (const auto& [name, entry] : out.classes)
            for (const model::static_field_desc& field : entry.static_fields)
                if (!field.is_located()) ++out.unlocated_statics;
        return out;
    }

#pragma endregion
}
