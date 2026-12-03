#include "netvar_dump.hh"
#include <core/log.hh>
#include <core/memory.hh>
#include <algorithm>
#include <map>
#include <unordered_set>
#include <vector>
#include <windows.h>

namespace source1 {
    namespace detail {
        std::string seconds(std::uint32_t ms) { return std::to_string(ms / 1000) + "s"; }

        void tally_widths(const RecvTable* table, std::unordered_set<const RecvTable*>& visited, std::map<core::address, std::pair<std::size_t, std::size_t>>& widths) {
            if (!core::is_readable(core::addr_of(table), sizeof(RecvTable)) || !visited.insert(table).second) return;
            if (table->m_nProps <= 0 || table->m_nProps > prop_ceiling) return;
            if (!core::is_readable(core::addr_of(table->m_pProps), sizeof(RecvProp) * static_cast<std::size_t>(table->m_nProps))) return;

            for (std::int32_t i = 0; i < table->m_nProps; ++i) {
                const RecvProp& prop = table->m_pProps[i];
                if (prop.m_RecvType == prop_type::data_table) { tally_widths(prop.m_pDataTable, visited, widths); continue; }
                if (prop.m_RecvType != prop_type::int32) continue;
                auto& slot = widths[core::addr_of(prop.m_ProxyFn)];
                slot.first = int_width(prop.m_ProxyFn);
                ++slot.second;
            }
        }
    }

#pragma region dump

    bool is_present() { return GetModuleHandleA(home_scope.data()) && !GetModuleHandleA(update::source2::module_name.data()); }

    client_handle wait_for_client(const wait_options& options, std::uint32_t& waited_ms, std::string& stuck_at) {
        client_handle out;
        for (waited_ms = 0; waited_ms <= options.timeout_ms; waited_ms += options.poll_ms) {
            const core::module_info module = core::find_module(home_scope.data());
            stuck_at = std::string(home_scope) + " is not loaded";
            if (module.is_valid()) {
                stuck_at = std::string(home_scope) + " answered none of " + std::string(update::source1::interfaces.front()) + " to " + std::string(update::source1::interfaces.back());
                out.client = acquire_client(module, out.interface_name);
                if (out.client) stuck_at = out.interface_name + " has no GetAllClasses getter with a readable class list in its first " + std::to_string(vtable_span) + " vtable slots";
                if (out.client) out.head = find_class_head(out.client, out.getter_index);
                if (out.head) return out;
            }
            Sleep(options.poll_ms);
        }
        return out;
    }

    std::string evidence(const client_handle& handle, const model::snapshot& shot) {
        const core::module_info module = core::find_module(home_scope.data());
        std::string out = "== netvar discovery ==\n";
        out += "interface " + handle.interface_name + "\n";
        out += "getter vtable slot " + std::to_string(handle.getter_index) + "\n";
        out += "client classes " + std::to_string(class_population(handle.head)) + "\n";
        out += "tables " + std::to_string(shot.classes.size()) + "\n";

        std::unordered_set<const RecvTable*> visited;
        std::map<core::address, std::pair<std::size_t, std::size_t>> widths;
        std::size_t count = 0;
        for (const ClientClass* cursor = handle.head; cursor && count < list_ceiling && core::is_readable(core::addr_of(cursor), sizeof(ClientClass)); cursor = cursor->m_pNext, ++count) detail::tally_widths(cursor->m_pRecvTable, visited, widths);

        std::vector<std::pair<core::address, std::pair<std::size_t, std::size_t>>> ranked(widths.begin(), widths.end());
        std::sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) { return a.second.second != b.second.second ? a.second.second > b.second.second : a.first < b.first; });
        out += "\n== int receive proxies by prop count ==\n";
        for (const auto& [proxy, found] : ranked) {
            const bool is_inside = module.base && proxy >= module.base && proxy < module.base + module.image_size;
            const std::string where = is_inside ? "client.dll+" + core::hex(proxy - module.base) : core::hex(proxy);
            out += std::to_string(found.second) + " x " + where + " width=" + (found.first ? std::to_string(found.first) : std::string("unknown, read as 4")) + "\n";
        }
        return out;
    }

    model::snapshot dump(const wait_options& options) {
        core::logger::info("[ wait ] holding until client.dll hands out its class list, up to " + detail::seconds(options.timeout_ms));
        std::uint32_t waited_ms = 0;
        std::string stuck_at;
        const client_handle handle = wait_for_client(options, waited_ms, stuck_at);
        if (!handle.is_valid()) { core::logger::error("[ wait ] no client class list after " + detail::seconds(waited_ms) + " -> " + stuck_at); return model::snapshot{}; }
        core::logger::success("[ netvars ] " + handle.interface_name + " at " + core::hex(core::addr_of(handle.client)) + ", class list from vtable slot " + std::to_string(handle.getter_index));

        model::snapshot shot = collect(handle);
        core::logger::info("[ netvars ] " + shot.layout);
        if (shot.classes.empty()) { core::logger::error("[ netvars ] the class list held no readable tables -> the RecvTable layout moved, compare diagnostic.txt against src/source1/sdk.hh"); return model::snapshot{}; }
        shot.evidence = evidence(handle, shot);
        return shot;
    }

#pragma endregion
}
