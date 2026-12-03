#include "dump.hh"
#include <core/log.hh>
#include <core/memory.hh>
#include <cstdio>
#include <windows.h>

namespace source2 {
    namespace detail {
        std::string seconds(std::uint32_t ms) { return std::to_string(ms / 1000) + "s"; }

        std::string hex_row(core::address at, std::ptrdiff_t from, std::ptrdiff_t to) {
            std::string out;
            char cell[4];
            for (std::ptrdiff_t i = from; i < to; ++i) {
                if (i > from) out += (i - from) % 8 ? " " : "  ";
                std::snprintf(cell, sizeof(cell), "%02X", core::read<std::uint8_t>(at + i, 0));
                out += cell;
            }
            return out;
        }

        std::string name_of(const CSchemaClassInfo* binding) { return core::read_string(core::addr_of(binding->m_pszName)); }
    }

#pragma region dump

    std::string evidence(const schema_handle& handle) {
        std::string out = "== static field shape candidates ==\n";
        if (handle.offsets.statics.board.empty()) out += "none scored above zero\n";
        for (const static_field_candidate& entry : handle.offsets.statics.board) out += entry.describe() + "\n";

        const std::vector<CSchemaClassInfo*> bindings = sample_class_bindings(handle, 24);
        out += "\n== class binding bytes 0x18..0x70 ==\n";
        out += "offsets  18-1F 20-27  28-2F 30-37  38-3F 40-47  48-4F 50-57  58-5F 60-67  68-6F\n";
        for (const CSchemaClassInfo* binding : bindings) out += detail::name_of(binding) + " " + detail::hex_row(core::addr_of(binding), 0x18, 0x70) + "\n";

        out += "\n== first field entry bytes 0x00..0x28 ==\n";
        for (const CSchemaClassInfo* binding : bindings) {
            if (!binding->m_nFieldCount) continue;
            const core::address fields = core::addr_of(binding->m_pFields);
            out += detail::name_of(binding) + " " + core::read_string(core::read<core::address>(fields)) + " " + detail::hex_row(fields, 0x00, 0x28) + "\n";
        }

        out += "\n== decoded, using the layout above ==\n";
        for (const CSchemaClassInfo* binding : bindings) out += detail::name_of(binding) + " size=" + core::hex(binding->m_nSize) + " fields=" + std::to_string(binding->m_nFieldCount) + " staticmeta=" + std::to_string(binding->m_nStaticMetadataCount) + " align=" + std::to_string(binding->m_nAlignment) + " bases=" + std::to_string(binding->m_nBaseClassCount) + " flags=" + core::hex(binding->m_nFlags) + "\n";
        return out;
    }

    bool is_present() { return GetModuleHandleA(update::source2::module_name.data()) != nullptr; }

    model::snapshot dump(const wait_options& options) {
        core::logger::info("[ wait ] holding until the schema stops growing, up to " + detail::seconds(options.timeout_ms));
        wait_result ready = wait_for_schema(options);
        if (!ready.is_valid()) { core::logger::error("[ wait ] no schema after " + detail::seconds(ready.waited_ms) + " -> inject while the game is running, not at launch"); return model::snapshot{}; }
        if (!ready.is_settled) core::logger::warning("[ wait ] timed out while the schema was still growing -> dumping what is there");
        core::logger::success("[ wait ] " + std::to_string(ready.population) + " bindings settled after " + detail::seconds(ready.waited_ms));

        schema_handle& handle = ready.handle;
        core::logger::success("[ schema ] system at " + core::hex(core::addr_of(handle.system)));
        core::logger::info("[ schema ] probing the static field layout, then walking every scope");
        model::snapshot shot = collect(handle);
        core::logger::info("[ schema ] " + describe(handle.offsets));
        if (shot.classes.empty()) { core::logger::error("[ schema ] the walk produced no classes -> the probe landed wrong"); return model::snapshot{}; }
        if (!shot.field_count()) core::logger::error("[ schema ] classes came back without fields -> the CSchemaClassInfo layout moved again, compare diagnostic.txt against sdk.hh");
        if (!shot.has_statics) core::logger::info("[ schema ] this build registers no static fields -> classes.hh gets no statics namespace");

        shot.evidence = evidence(handle);
        return shot;
    }

#pragma endregion
}
