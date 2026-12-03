#include "netvars.hh"
#include <core/memory.hh>
#include <source1/netvar_runtime.hh>
#include <algorithm>
#include <unordered_map>
#include <unordered_set>

namespace source1 {
    namespace detail {
        using create_interface_fn = void* (*)(const char*, int*);

        std::string text_at(const void* pointer) { return core::read_string(core::addr_of(pointer)); }

        bool is_table(const RecvTable* table) {
            if (!core::is_readable(core::addr_of(table), sizeof(RecvTable))) return false;
            if (table->m_nProps < 0 || table->m_nProps > prop_ceiling) return false;
            if (!core::looks_like_identifier(text_at(table->m_pNetTableName))) return false;
            return !table->m_nProps || core::is_readable(core::addr_of(table->m_pProps), sizeof(RecvProp) * static_cast<std::size_t>(table->m_nProps));
        }

        bool is_class(const ClientClass* entry) {
            if (!core::is_readable(core::addr_of(entry), sizeof(ClientClass))) return false;
            if (!core::looks_like_identifier(text_at(entry->m_pNetworkName))) return false;
            return is_table(entry->m_pRecvTable);
        }

        bool is_class_list(const ClientClass* head) {
            std::size_t count = 0;
            for (const ClientClass* cursor = head; cursor && count < list_ceiling; cursor = cursor->m_pNext, ++count)
                if (!is_class(cursor)) return false;
            return count > 0;
        }

        const ClientClass* read_getter(core::address function) {
            if constexpr (sizeof(core::address) == 8) {
                if (core::read<std::uint8_t>(function) != 0x48 || core::read<std::uint8_t>(function + 1) != 0x8B || core::read<std::uint8_t>(function + 2) != 0x05) return nullptr;
                if (core::read<std::uint8_t>(function + 7) != 0xC3) return nullptr;
                const core::address global = function + 7 + static_cast<core::address>(static_cast<std::intptr_t>(core::read<std::int32_t>(function + 3)));
                return core::read<const ClientClass*>(global);
            }
            else {
                if (core::read<std::uint8_t>(function) != 0xA1 || core::read<std::uint8_t>(function + 5) != 0xC3) return nullptr;
                return core::read<const ClientClass*>(static_cast<core::address>(core::read<std::uint32_t>(function + 1)));
            }
        }

        bool is_array_table(const RecvTable* table) {
            if (!table->m_nProps) return false;
            const std::string first = text_at(table->m_pProps[0].m_pVarName);
            return !first.empty() && std::all_of(first.begin(), first.end(), [](char letter) { return letter >= '0' && letter <= '9'; });
        }

        const CRecvPropExtra_UtlVector* vector_extra(const RecvTable* table) {
            if (!table->m_nProps) return nullptr;
            const RecvProp& length = table->m_pProps[0];
            if (length.m_RecvType != prop_type::data_table || text_at(length.m_pVarName) != "lengthproxy") return nullptr;
            const auto* extra = static_cast<const CRecvPropExtra_UtlVector*>(length.m_pExtraData);
            return core::is_readable(core::addr_of(extra), sizeof(CRecvPropExtra_UtlVector)) ? extra : nullptr;
        }

        bool starts_with(const std::string& value, const char* prefix) { return value.rfind(prefix, 0) == 0; }

        bool is_flag_name(const std::string& name) {
            for (const std::string prefix : { "m_b", "m_is", "m_has" })
                if (name.size() > prefix.size() && starts_with(name, prefix.c_str()) && name[prefix.size()] >= 'A' && name[prefix.size()] <= 'Z') return true;
            return false;
        }

        model::type_node builtin(model::builtin_type kind) {
            model::type_node out;
            out.category = model::type_category::builtin;
            out.builtin = kind;
            return out;
        }

        model::type_node atomic(const char* name) {
            model::type_node out;
            out.category = model::type_category::atomic;
            out.atomic = model::atomic_category::basic;
            out.name = name;
            return out;
        }

        model::type_node vector_of(model::type_node element) {
            model::type_node out;
            out.category = model::type_category::atomic;
            out.atomic = model::atomic_category::collection_of_t;
            out.name = "CUtlVector";
            out.args.push_back(std::move(element));
            return out;
        }

        model::type_node array_of(model::type_node element, std::uint32_t count, std::uint32_t element_size) {
            model::type_node out;
            out.category = model::type_category::fixed_array;
            out.array_count = count;
            out.element_size = element_size;
            out.name = element.name + "[" + std::to_string(count) + "]";
            out.args.push_back(std::move(element));
            return out;
        }

        model::builtin_type integer_of(std::size_t width, bool is_unsigned) {
            if (width == 1) return is_unsigned ? model::builtin_type::uint8 : model::builtin_type::int8;
            if (width == 2) return is_unsigned ? model::builtin_type::uint16 : model::builtin_type::int16;
            if (width == 8) return is_unsigned ? model::builtin_type::uint64 : model::builtin_type::int64;
            return is_unsigned ? model::builtin_type::uint32 : model::builtin_type::int32;
        }

        struct typed {
            model::type_node type;
            std::uint32_t width = 0;
        };

        typed scalar_of(const RecvProp& prop, const std::string& name) {
            switch (prop.m_RecvType) {
            case prop_type::int32: {
                const std::size_t measured = int_width(prop.m_ProxyFn);
                const std::size_t width = measured ? measured : 4;
                if (width == 4 && starts_with(name, "m_h")) return typed{ atomic("CBaseHandle"), 4 };
                if (width == 1 && is_flag_name(name)) return typed{ builtin(model::builtin_type::type_bool), 1 };
                return typed{ builtin(integer_of(width, (prop.m_Flags & prop_unsigned) != 0)), static_cast<std::uint32_t>(width) };
            }
            case prop_type::float32: return typed{ builtin(model::builtin_type::float32), 4 };
            case prop_type::vector: return typed{ atomic(starts_with(name, "m_ang") ? "QAngle" : "Vector"), 12 };
            case prop_type::vector_xy: return typed{ atomic("Vector"), 12 };
            case prop_type::string: {
                const std::uint32_t length = prop.m_StringBufferSize > 0 ? static_cast<std::uint32_t>(prop.m_StringBufferSize) : 1;
                return typed{ array_of(builtin(model::builtin_type::type_char), length, 1), length };
            }
            case prop_type::int64: return typed{ builtin((prop.m_Flags & prop_unsigned) ? model::builtin_type::uint64 : model::builtin_type::int64), 8 };
            case prop_type::array:
            case prop_type::data_table: break;
            }
            return typed{ builtin(model::builtin_type::int32), 4 };
        }

        struct walker {
            model::snapshot& shot;
            std::unordered_map<const RecvTable*, std::string> owners;
            std::unordered_map<const RecvTable*, std::uint32_t> sizes;

            std::string name_of(const RecvTable* table) const {
                const auto owner = owners.find(table);
                return owner != owners.end() ? owner->second : text_at(table->m_pNetTableName);
            }

            typed array_field(const RecvTable* table) {
                const RecvProp& first = table->m_pProps[0];
                const typed element = scalar_of(first, text_at(first.m_pVarName));
                const std::uint32_t count = static_cast<std::uint32_t>(table->m_nProps);
                const std::int32_t stride = count > 1 ? table->m_pProps[1].m_Offset - first.m_Offset : static_cast<std::int32_t>(element.width);
                const std::uint32_t element_size = stride > 0 ? static_cast<std::uint32_t>(stride) : element.width;
                return typed{ array_of(element.type, count, element_size), element_size * count };
            }

            typed vector_field(const RecvTable* table, const CRecvPropExtra_UtlVector& extra, const std::string& name) {
                const std::uint32_t width = sizeof(void*) == 8 ? 0x20 : 0x14;
                if (table->m_nProps < 2) return typed{ vector_of(builtin(model::builtin_type::uint8)), width };

                RecvProp element = table->m_pProps[1];
                if (element.m_RecvType != prop_type::data_table) {
                    element.m_ProxyFn = extra.m_ProxyFn;
                    return typed{ vector_of(scalar_of(element, name).type), width };
                }
                if (!is_table(element.m_pDataTable)) return typed{ vector_of(builtin(model::builtin_type::uint8)), width };

                model::type_node item;
                item.category = model::type_category::declared_class;
                item.name = name_of(element.m_pDataTable);
                visit(element.m_pDataTable);
                const auto described = shot.classes.find(item.name);
                if (described != shot.classes.end() && extra.m_ElementStride > 0) described->second.size = std::max(described->second.size, static_cast<std::uint32_t>(extra.m_ElementStride));
                return typed{ vector_of(std::move(item)), width };
            }

            typed field_of(const RecvProp& prop, const std::string& name) {
                if (prop.m_RecvType == prop_type::array) {
                    if (!core::is_readable(core::addr_of(prop.m_pArrayProp), sizeof(RecvProp))) return typed{};
                    const typed element = scalar_of(*prop.m_pArrayProp, name);
                    const std::uint32_t count = prop.m_nElements > 0 ? static_cast<std::uint32_t>(prop.m_nElements) : 1;
                    const std::uint32_t stride = prop.m_ElementStride > 0 ? static_cast<std::uint32_t>(prop.m_ElementStride) : element.width;
                    return typed{ array_of(element.type, count, stride), stride * count };
                }
                if (prop.m_RecvType != prop_type::data_table) return scalar_of(prop, name);

                const RecvTable* child = prop.m_pDataTable;
                if (const CRecvPropExtra_UtlVector* extra = vector_extra(child)) return vector_field(child, *extra, name);
                if (is_array_table(child)) return array_field(child);

                model::type_node out;
                out.category = model::type_category::declared_class;
                out.name = name_of(child);
                return typed{ out, visit(child) };
            }

            void gather(const RecvTable* table, model::class_desc& entry, std::unordered_set<std::string>& taken, std::uint32_t& extent) {
                for (std::int32_t i = 0; i < table->m_nProps; ++i) {
                    const RecvProp& prop = table->m_pProps[i];
                    const std::string name = text_at(prop.m_pVarName);
                    if (name.empty() || prop.m_bInsideArray) continue;

                    const bool is_nested = prop.m_RecvType == prop_type::data_table && is_table(prop.m_pDataTable);
                    if (prop.m_RecvType == prop_type::data_table && !is_nested) continue;
                    if (is_nested && name == "baseclass") {
                        entry.base = name_of(prop.m_pDataTable);
                        extent = std::max(extent, visit(prop.m_pDataTable));
                        continue;
                    }

                    const CRecvPropExtra_UtlVector* extra = is_nested ? vector_extra(prop.m_pDataTable) : nullptr;
                    const bool is_array = is_nested && !extra && is_array_table(prop.m_pDataTable);
                    if (is_nested && !extra && !is_array && !prop.m_Offset) {
                        gather(prop.m_pDataTable, entry, taken, extent);
                        continue;
                    }

                    typed found = field_of(prop, name);
                    if (found.type.category == model::type_category::none) continue;
                    std::int32_t offset = prop.m_Offset;
                    if (extra) offset = extra->m_Offset;
                    if (is_array) offset += prop.m_pDataTable->m_pProps[0].m_Offset;
                    if (offset < 0 || !taken.insert(name).second) continue;

                    model::field_desc field;
                    field.name = name;
                    field.type = std::move(found.type);
                    field.offset = offset;
                    entry.fields.push_back(std::move(field));
                    extent = std::max(extent, static_cast<std::uint32_t>(offset) + found.width);
                }
            }

            std::uint32_t visit(const RecvTable* table) {
                const auto known = sizes.find(table);
                if (known != sizes.end()) return known->second;
                sizes[table] = 0;

                model::class_desc entry;
                entry.name = name_of(table);
                entry.scope = std::string(home_scope);
                entry.module = std::string(home_scope);
                std::unordered_set<std::string> taken;
                std::uint32_t extent = 0;
                gather(table, entry, taken, extent);

                std::stable_sort(entry.fields.begin(), entry.fields.end(), [](const model::field_desc& a, const model::field_desc& b) { return a.offset < b.offset; });
                entry.size = (extent + 3u) & ~3u;
                sizes[table] = entry.size;
                const std::string key = entry.name;
                shot.classes.emplace(key, std::move(entry));
                return sizes[table];
            }
        };
    }

#pragma region discovery

    void* acquire_client(const core::module_info& module, std::string& interface_name) {
        const auto create_interface = reinterpret_cast<detail::create_interface_fn>(core::find_export(module, "CreateInterface"));
        if (!create_interface) return nullptr;

        for (std::string_view name : update::source1::interfaces) {
            void* client = create_interface(name.data(), nullptr);
            if (!client) continue;
            interface_name = std::string(name);
            return client;
        }
        return nullptr;
    }

    const ClientClass* find_class_head(void* client, std::size_t& getter_index) {
        const core::address table = core::read<core::address>(core::addr_of(client));
        if (!table) return nullptr;
        for (std::size_t i = 0; i < vtable_span; ++i) {
            const core::address function = core::read<core::address>(table + i * sizeof(core::address));
            if (!core::is_code(function)) continue;
            const ClientClass* head = detail::read_getter(function);
            if (!head || !detail::is_class_list(head)) continue;
            getter_index = i;
            return head;
        }
        return nullptr;
    }

    std::size_t class_population(const ClientClass* head) {
        std::size_t count = 0;
        for (const ClientClass* cursor = head; cursor && count < list_ceiling && detail::is_class(cursor); cursor = cursor->m_pNext) ++count;
        return count;
    }

#pragma endregion

#pragma region traversal

    std::size_t int_width(const void* proxy) {
        const core::address at = core::addr_of(proxy);
        std::uint8_t code[48]{};
        for (std::size_t i = 0; i < sizeof(code); ++i) code[i] = core::read<std::uint8_t>(at + i, 0xCC);

        std::size_t end = 0;
        while (end < sizeof(code) && code[end] != 0xC3) ++end;
        if (end == sizeof(code) || end < 3) return 0;
        if (code[end - 1] == 0x5D) --end;

        const std::uint8_t modrm = code[end - 1];
        const std::uint8_t opcode = code[end - 2];
        if ((modrm & 0xC0) || (modrm & 7) == 4 || (modrm & 7) == 5) return 0;
        if (opcode != 0x88 && opcode != 0x89) return 0;

        std::size_t cursor = end - 2;
        std::uint8_t rex = 0;
        if constexpr (sizeof(core::address) == 8)
            if (cursor && (code[cursor - 1] & 0xF0) == 0x40) rex = code[--cursor];
        const bool is_word = cursor && code[cursor - 1] == 0x66;
        if (opcode == 0x88) return 1;
        if (rex & 0x08) return 8;
        return is_word ? 2 : 4;
    }

    model::snapshot collect(const client_handle& handle) {
        model::snapshot out;
        detail::walker walk{ out };
        std::size_t count = 0;
        for (const ClientClass* cursor = handle.head; cursor && count < list_ceiling && detail::is_class(cursor); cursor = cursor->m_pNext, ++count)
            walk.owners.emplace(cursor->m_pRecvTable, detail::text_at(cursor->m_pNetworkName));

        count = 0;
        for (const ClientClass* cursor = handle.head; cursor && count < list_ceiling && detail::is_class(cursor); cursor = cursor->m_pNext, ++count) walk.visit(cursor->m_pRecvTable);

        model::scope_desc scope;
        scope.name = std::string(home_scope);
        for (const auto& [name, entry] : out.classes) scope.classes.push_back(name);
        out.scopes.push_back(std::move(scope));
        out.layout = "interface=" + handle.interface_name + " getter=" + std::to_string(handle.getter_index) + " client_classes=" + std::to_string(count) + " tables=" + std::to_string(out.classes.size());
        out.runtime = engine_runtime(handle.interface_name);
        return out;
    }

#pragma endregion
}
