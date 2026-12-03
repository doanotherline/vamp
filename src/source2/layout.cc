#include "layout.hh"
#include <core/decode.hh>
#include <core/log.hh>
#include <core/scan.hh>
#include <source2/reading.hh>
#include <update.hxx>
#include <algorithm>
#include <array>

namespace source2 {
    namespace detail {
        using create_interface_fn = void* (*)(const char*, int*);
        using scope_vector = CUtlVectorLite<CSchemaSystemTypeScope*>;

        enum class verdict : std::uint8_t {
            bad,
            weak,
            strong
        };

        struct probe_score {
            std::size_t strong = 0;
            std::size_t weak = 0;
            std::size_t bad = 0;

            [[nodiscard]] bool accepts(std::size_t needed) const noexcept { return strong >= needed && strong > bad * 4; }
        };

        inline constexpr std::size_t probe_sample_ceiling = 512;
        inline constexpr std::size_t probe_chain_ceiling = 32;

        bool is_identifier_at(const void* pointer) { return core::looks_like_identifier(text_at(pointer)); }

        verdict judge_class_binding(void* candidate) {
            const CSchemaClassInfo* binding = static_cast<const CSchemaClassInfo*>(candidate);
            if (!core::is_readable(core::addr_of(binding), sizeof(CSchemaClassInfo))) return verdict::bad;
            if (!is_identifier_at(binding->m_pszName)) return verdict::bad;
            if (binding->m_nSize > 0x400000) return verdict::bad;
            if (binding->m_nFieldCount > 0x1000) return verdict::bad;
            if (binding->m_nStaticMetadataCount > 0x400) return verdict::bad;
            if (!binding->m_nFieldCount) return verdict::weak;
            if (!core::is_readable(core::addr_of(binding->m_pFields), sizeof(CSchemaClassFieldData))) return verdict::weak;
            if (!is_identifier_at(binding->m_pFields[0].m_pszName)) return verdict::weak;
            if (!is_plausible_type(binding->m_pFields[0].m_pType)) return verdict::weak;
            return verdict::strong;
        }

        verdict judge_enum_binding(void* candidate) {
            const CSchemaEnumInfo* binding = static_cast<const CSchemaEnumInfo*>(candidate);
            if (!core::is_readable(core::addr_of(binding), sizeof(CSchemaEnumInfo))) return verdict::bad;
            if (!is_identifier_at(binding->m_pszName)) return verdict::bad;
            if (binding->m_nEnumeratorCount > 0x4000) return verdict::bad;
            if (binding->m_nStaticMetadataCount > 0x400) return verdict::bad;
            if (!binding->m_nEnumeratorCount) return verdict::weak;
            if (!core::is_readable(core::addr_of(binding->m_pEnumerators), sizeof(CSchemaEnumeratorInfoData))) return verdict::weak;
            if (!is_identifier_at(binding->m_pEnumerators[0].m_pszName)) return verdict::weak;
            return verdict::strong;
        }

        void tally(probe_score& score, verdict call) {
            if (call == verdict::bad) ++score.bad;
            else if (call == verdict::strong) ++score.strong;
            else ++score.weak;
        }

        probe_score probe_hash(core::address at, verdict (*judge)(void*)) {
            probe_score out;
            if (!core::is_readable(at, sizeof(CUtlTSHash))) { out.bad = 1; return out; }

            const CUtlTSHash* table = reinterpret_cast<const CUtlTSHash*>(at);
            std::size_t seen = 0;
            for (std::size_t i = 0; i < tshash_bucket_count && seen < probe_sample_ceiling; ++i) {
                const tshash_bucket& bucket = table->m_aBuckets[i];
                for (tshash_entry* head : { bucket.m_pFirstUncommitted, bucket.m_pFirst }) {
                    std::size_t hops = 0;
                    for (tshash_entry* cursor = head; cursor && hops < probe_chain_ceiling && seen < probe_sample_ceiling; ++hops) {
                        if (!core::is_readable(core::addr_of(cursor), sizeof(tshash_entry))) { ++out.bad; break; }
                        if (cursor->m_pData) { ++seen; tally(out, judge(cursor->m_pData)); }
                        cursor = cursor->m_pNext;
                    }
                }
            }
            return out;
        }

        probe_score score_across(const std::vector<void*>& scopes, std::ptrdiff_t candidate, verdict (*judge)(void*)) {
            probe_score total;
            for (void* scope : scopes) {
                const probe_score one = probe_hash(core::addr_of(scope) + candidate, judge);
                total.strong += one.strong;
                total.weak += one.weak;
                total.bad += one.bad;
            }
            return total;
        }

        std::vector<std::ptrdiff_t> vtable_member_offsets(void* instance) {
            std::vector<std::ptrdiff_t> out;
            const core::address table = core::vtable_of(instance);
            if (!table) return out;

            for (std::size_t i = 0; i < 64; ++i) {
                const core::address entry = core::read<core::address>(table + i * sizeof(core::address));
                if (!core::is_code(entry)) break;
                std::int32_t offset = 0;
                if (!core::read_member_offset(entry, 0x30, offset)) continue;
                if (offset < update::source2::table_window_from || offset > update::source2::table_window_to) continue;
                out.push_back(offset);
            }
            return out;
        }

        std::vector<std::ptrdiff_t> candidate_offsets(const std::vector<void*>& scopes) {
            std::vector<std::ptrdiff_t> out;
            for (void* scope : scopes) {
                for (std::ptrdiff_t found : vtable_member_offsets(scope))
                    if (std::find(out.begin(), out.end(), found) == out.end()) out.push_back(found);
                if (!out.empty()) break;
            }
            return out;
        }

        bool is_listing(const scope_vector* vector) {
            if (!core::is_readable(core::addr_of(vector), sizeof(*vector))) return false;
            if (!vector->m_Size || vector->m_Size > scope_count_ceiling) return false;
            return core::is_readable(core::addr_of(vector->m_pElements), sizeof(void*) * vector->m_Size);
        }

        bool is_structural_scope(void* candidate) {
            const core::address at = core::addr_of(candidate);
            if (!core::is_readable(at, scope_extent)) return false;
            if (!core::is_code(core::read<core::address>(core::read<core::address>(at)))) return false;
            return !core::read_string(at + scope_name, scope_name_capacity).empty();
        }

        bool is_scope_vector(core::address system, std::ptrdiff_t candidate) {
            const scope_vector* vector = reinterpret_cast<const scope_vector*>(system + candidate);
            if (!is_listing(vector)) return false;

            const std::uint32_t looked = std::min<std::uint32_t>(vector->m_Size, 8);
            for (std::uint32_t i = 0; i < looked; ++i)
                if (!is_structural_scope(vector->m_pElements[i])) return false;
            return true;
        }

        bool is_empty_vector(core::address system, std::ptrdiff_t candidate) { return core::is_readable(system + candidate, sizeof(scope_vector)) && !core::read<std::uint32_t>(system + candidate); }

        bool find_type_scopes(core::address system, std::ptrdiff_t declared_classes, std::ptrdiff_t& found) {
            for (std::ptrdiff_t candidate = update::source2::type_scope_window_from; candidate <= update::source2::type_scope_window_to; candidate += 8) {
                if (!is_scope_vector(system, candidate)) continue;

                const scope_vector* vector = reinterpret_cast<const scope_vector*>(system + candidate);
                bool has_table = false;
                for (std::uint32_t i = 0; i < vector->m_Size && i < 8 && !has_table; ++i) has_table = probe_hash(core::addr_of(vector->m_pElements[i]) + declared_classes, judge_class_binding).accepts(2);
                if (!has_table) continue;

                found = candidate;
                return true;
            }
            return false;
        }

        template <std::size_t N> std::vector<std::ptrdiff_t> signature_offsets(const core::module_info& module, const std::array<update::source2::offset_signature, N>& signatures) {
            std::vector<std::ptrdiff_t> out;
            if (!module.is_valid()) return out;

            for (const update::source2::offset_signature& signature : signatures) {
                for (core::address hit : core::find_pattern(module.text, signature.pattern)) {
                    const std::ptrdiff_t found = core::read<std::int32_t>(hit + signature.operand) + signature.adjust;
                    if (std::find(out.begin(), out.end(), found) == out.end()) out.push_back(found);
                }
            }
            return out;
        }

        void take_signature_tables(const core::module_info& module, layout_offsets& found) {
            std::vector<std::ptrdiff_t> tables = signature_offsets(module, update::source2::declared_table_signatures);
            if (tables.size() != 2) return;

            std::sort(tables.begin(), tables.end());
            found.declared_classes = tables[0];
            found.declared_enums = tables[1];
            found.declared_classes_origin = offset_origin::signature;
            found.declared_enums_origin = offset_origin::signature;
        }

        void take_signature_scopes(const core::module_info& module, core::address system, layout_offsets& found) {
            for (std::ptrdiff_t candidate : signature_offsets(module, update::source2::type_scope_signatures)) {
                if (!is_scope_vector(system, candidate) && !is_empty_vector(system, candidate)) continue;
                found.type_scopes = candidate;
                found.type_scopes_origin = offset_origin::signature;
                return;
            }
        }

        void check_signature_tables(const std::vector<void*>& scopes, layout_offsets& found) {
            if (found.declared_classes_origin != offset_origin::signature) return;

            const layout_offsets baked;
            const probe_score as_class = score_across(scopes, found.declared_classes, judge_class_binding);
            const probe_score as_enum = score_across(scopes, found.declared_enums, judge_enum_binding);
            if (as_class.bad <= as_class.strong && as_enum.bad <= as_enum.strong) return;

            found.declared_classes = baked.declared_classes;
            found.declared_enums = baked.declared_enums;
            found.declared_classes_origin = offset_origin::baked;
            found.declared_enums_origin = offset_origin::baked;
        }

        void probe_tables(const std::vector<void*>& scopes, layout_offsets& found) {
            if (found.declared_classes_origin != offset_origin::baked) return;

            probe_score best_classes;
            probe_score best_enums;
            for (std::ptrdiff_t candidate : candidate_offsets(scopes)) {
                const probe_score as_class = score_across(scopes, candidate, judge_class_binding);
                if (as_class.accepts(8) && as_class.strong > best_classes.strong) {
                    best_classes = as_class;
                    found.declared_classes = candidate;
                    found.declared_classes_origin = offset_origin::probed;
                }
                const probe_score as_enum = score_across(scopes, candidate, judge_enum_binding);
                if (as_enum.accepts(8) && as_enum.strong > best_enums.strong) {
                    best_enums = as_enum;
                    found.declared_enums = candidate;
                    found.declared_enums_origin = offset_origin::probed;
                }
            }

            const bool is_classes_probed = found.declared_classes_origin == offset_origin::probed;
            const bool is_enums_probed = found.declared_enums_origin == offset_origin::probed;
            if (is_classes_probed && is_enums_probed && found.declared_classes == found.declared_enums) {
                if (best_classes.strong >= best_enums.strong) found.declared_enums_origin = offset_origin::baked;
                else found.declared_classes_origin = offset_origin::baked;
            }
            if (found.declared_enums_origin == offset_origin::baked && found.declared_classes_origin == offset_origin::probed) found.declared_enums = found.declared_classes + static_cast<std::ptrdiff_t>(sizeof(CUtlTSHash));
            if (found.declared_classes_origin == offset_origin::baked && found.declared_enums_origin == offset_origin::probed) found.declared_classes = found.declared_enums - static_cast<std::ptrdiff_t>(sizeof(CUtlTSHash));
        }

        std::vector<void*> scope_set(core::address system, std::ptrdiff_t vector_at) {
            std::vector<void*> out;
            const scope_vector* vector = reinterpret_cast<const scope_vector*>(system + vector_at);
            if (!is_listing(vector)) return out;

            for (std::uint32_t i = 0; i < vector->m_Size; ++i) {
                void* scope = vector->m_pElements[i];
                if (scope && std::find(out.begin(), out.end(), scope) == out.end()) out.push_back(scope);
            }
            for (std::size_t i = 0, planted = out.size(); i < planted; ++i) {
                void* shared = core::read<void*>(core::addr_of(out[i]) + scope_global);
                if (!is_scope_readable(shared)) continue;
                if (std::find(out.begin(), out.end(), shared) == out.end()) out.push_back(shared);
            }
            return out;
        }

        const char* origin_of(offset_origin origin) noexcept {
            if (origin == offset_origin::signature) return " sig";
            if (origin == offset_origin::probed) return " probed";
            return " baked";
        }
    }

#pragma region resolution

    void* acquire_system(const core::module_info& module) {
        if (!module.is_valid()) return nullptr;
        const detail::create_interface_fn create_interface = reinterpret_cast<detail::create_interface_fn>(core::find_export(module, "CreateInterface"));
        if (!create_interface) return nullptr;

        for (std::string_view version : update::source2::interfaces) {
            int status = 0;
            void* system = create_interface(version.data(), &status);
            if (system && core::is_code(core::read<core::address>(core::vtable_of(system)))) return system;
        }
        return nullptr;
    }

    bool resolve_offsets(schema_handle& handle) {
        if (!handle.is_valid()) return false;
        const core::address system = core::addr_of(handle.system);
        layout_offsets found;

        detail::take_signature_tables(handle.module, found);
        detail::take_signature_scopes(handle.module, system, found);
        if (found.type_scopes_origin == offset_origin::baked && detail::find_type_scopes(system, found.declared_classes, found.type_scopes)) found.type_scopes_origin = offset_origin::probed;

        const std::vector<void*> scopes = detail::scope_set(system, found.type_scopes);
        if (!scopes.empty()) {
            detail::check_signature_tables(scopes, found);
            detail::probe_tables(scopes, found);
        }

        handle.offsets = found;
        return found.type_scopes_origin != offset_origin::baked || found.declared_classes_origin != offset_origin::baked || found.declared_enums_origin != offset_origin::baked;
    }

    std::string static_field_layout::describe() const {
        return "count@" + core::hex(static_cast<std::uint64_t>(count_offset)) + "/u" + std::to_string(count_width * 8) + "/array@" + core::hex(static_cast<std::uint64_t>(array_offset)) + "/stride" + core::hex(stride) + " x" + std::to_string(confirmations);
    }

    std::string static_field_candidate::describe() const {
        return "count@" + core::hex(static_cast<std::uint64_t>(count_offset)) + "/u" + std::to_string(count_width * 8) + " array@" + core::hex(static_cast<std::uint64_t>(array_offset)) + " stride" + core::hex(stride) + " carrying=" + std::to_string(carrying) + " ok=" + std::to_string(confirmed) + " bad=" + std::to_string(rejected);
    }

    std::string describe(const layout_offsets& offsets) {
        std::string out = "type_scopes=" + core::hex(static_cast<std::uint64_t>(offsets.type_scopes)) + detail::origin_of(offsets.type_scopes_origin);
        out += " classes=" + core::hex(static_cast<std::uint64_t>(offsets.declared_classes)) + detail::origin_of(offsets.declared_classes_origin);
        out += " enums=" + core::hex(static_cast<std::uint64_t>(offsets.declared_enums)) + detail::origin_of(offsets.declared_enums_origin);
        if (!offsets.is_statics_probed) return out + " statics=unprobed";
        if (!offsets.statics.is_found) return out + " statics=none";
        return out + " statics=" + offsets.statics.describe();
    }

#pragma endregion

#pragma region reachable views

    std::vector<CSchemaSystemTypeScope*> type_scopes(const schema_handle& handle) {
        if (!handle.is_valid()) return std::vector<CSchemaSystemTypeScope*>{};
        const detail::scope_vector* vector = reinterpret_cast<const detail::scope_vector*>(core::addr_of(handle.system) + handle.offsets.type_scopes);
        if (!detail::is_listing(vector)) return std::vector<CSchemaSystemTypeScope*>{};
        return std::vector<CSchemaSystemTypeScope*>(vector->m_pElements, vector->m_pElements + vector->m_Size);
    }

    CUtlTSHash* declared_classes_of(const schema_handle& handle, CSchemaSystemTypeScope* scope) {
        if (!scope) return nullptr;
        return reinterpret_cast<CUtlTSHash*>(core::addr_of(scope) + handle.offsets.declared_classes);
    }

    CUtlTSHash* declared_enums_of(const schema_handle& handle, CSchemaSystemTypeScope* scope) {
        if (!scope) return nullptr;
        return reinterpret_cast<CUtlTSHash*>(core::addr_of(scope) + handle.offsets.declared_enums);
    }

#pragma endregion
}
