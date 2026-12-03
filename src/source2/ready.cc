#include "walk.hh"
#include <source2/reading.hh>
#include <windows.h>

namespace source2 {
    namespace detail {
        std::size_t count_chain(const CUtlTSHash* table) {
            if (!core::is_readable(core::addr_of(table), sizeof(CUtlTSHash))) return 0;

            std::size_t total = 0;
            for (const tshash_bucket& bucket : table->m_aBuckets) {
                tshash_entry* head = bucket.m_pFirstUncommitted ? bucket.m_pFirstUncommitted : bucket.m_pFirst;
                std::size_t hops = 0;
                for (tshash_entry* cursor = head; cursor && hops < chain_ceiling; ++hops) {
                    if (!core::is_readable(core::addr_of(cursor), sizeof(tshash_entry))) break;
                    if (cursor->m_pData) ++total;
                    cursor = cursor->m_pNext;
                }
            }
            return total;
        }

        void connect(schema_handle& handle) {
            handle.module = core::find_module(update::source2::module_name.data());
            if (handle.module.is_valid()) handle.system = acquire_system(handle.module);
            if (handle.is_valid()) resolve_offsets(handle);
        }
    }

#pragma region readiness

    std::size_t binding_population(const schema_handle& handle) {
        std::size_t total = 0;
        for (CSchemaSystemTypeScope* scope : type_scopes(handle)) {
            if (!is_scope_readable(scope)) continue;
            total += detail::count_chain(declared_classes_of(handle, scope));
            total += detail::count_chain(declared_enums_of(handle, scope));
        }
        return total;
    }

    wait_result wait_for_schema(const wait_options& options) {
        wait_result out;
        std::size_t previous = 0;
        std::uint32_t steady = 0;

        while (out.waited_ms <= options.timeout_ms) {
            if (!out.handle.is_valid()) detail::connect(out.handle);
            if (out.handle.is_valid()) {
                out.population = binding_population(out.handle);
                steady = out.population && out.population == previous ? steady + 1 : 0;
                previous = out.population;
                if (out.population && steady >= options.settle_polls) { out.is_settled = true; return out; }
            }

            Sleep(options.poll_ms);
            out.waited_ms += options.poll_ms;
        }
        return out;
    }

#pragma endregion
}
