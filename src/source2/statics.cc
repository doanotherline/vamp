#include "walk.hh"
#include <core/log.hh>
#include <source2/reading.hh>
#include <algorithm>

namespace source2 {
    namespace detail {
        inline constexpr std::size_t static_needed = 8;
        inline constexpr std::size_t static_sample = 256;
        inline constexpr std::size_t static_give_up = 48;
        inline constexpr std::size_t board_size = 12;

        bool is_plausible_static_entry(core::address entry) {
            if (!core::is_readable(entry, 0x18)) return false;
            if (!core::looks_like_identifier(core::read_string(core::read<core::address>(entry)))) return false;
            if (!is_plausible_type(core::read<CSchemaType*>(entry + 0x08))) return false;
            return core::is_readable(core::read<core::address>(entry + 0x10), 1);
        }

        static_field_candidate score_shape(const std::vector<CSchemaClassInfo*>& bindings, static_field_candidate shape) {
            for (CSchemaClassInfo* binding : bindings) {
                const core::address at = core::addr_of(binding);
                const std::uint32_t count = read_count(at, shape.count_offset, shape.count_width);
                if (!count || count > 0x400) continue;

                ++shape.carrying;
                const core::address array = core::read<core::address>(at + shape.array_offset);
                if (!core::is_readable(array, shape.stride)) { ++shape.rejected; continue; }

                const std::size_t probe = count < 4 ? count : 4;
                bool is_clean = true;
                for (std::size_t i = 0; i < probe && is_clean; ++i) is_clean = is_plausible_static_entry(array + i * shape.stride);
                if (is_clean) ++shape.confirmed;
                else ++shape.rejected;
                if (!shape.confirmed && shape.rejected >= static_give_up) break;
            }
            return shape;
        }

        std::vector<static_field_candidate> score_board(const std::vector<CSchemaClassInfo*>& bindings) {
            std::vector<static_field_candidate> out;
            for (std::ptrdiff_t count_at = 0x22; count_at <= 0x2f; ++count_at) {
                for (std::size_t width : { std::size_t(1), std::size_t(2) }) {
                    if (width == 2 && (count_at & 1)) continue;
                    for (std::ptrdiff_t array_at = 0x30; array_at <= 0x68; array_at += 8) {
                        for (std::size_t stride : { std::size_t(0x10), std::size_t(0x18), std::size_t(0x20), std::size_t(0x28) }) {
                            const static_field_candidate scored = score_shape(bindings, static_field_candidate{ count_at, width, array_at, stride });
                            if (scored.confirmed) out.push_back(scored);
                        }
                    }
                }
            }

            std::sort(out.begin(), out.end(), [](const static_field_candidate& a, const static_field_candidate& b) { return a.confirmed != b.confirmed ? a.confirmed > b.confirmed : a.rejected < b.rejected; });
            if (out.size() > board_size) out.resize(board_size);
            return out;
        }

        static_field_layout pick(const std::vector<static_field_candidate>& board) {
            static_field_layout out;
            out.board = board;
            for (const static_field_candidate& entry : board) {
                if (entry.confirmed < static_needed) continue;
                if (entry.rejected * 4 >= entry.confirmed) continue;

                out.count_offset = entry.count_offset;
                out.count_width = entry.count_width;
                out.array_offset = entry.array_offset;
                out.stride = entry.stride;
                out.confirmations = entry.confirmed;
                out.is_found = true;
                return out;
            }
            return out;
        }
    }

#pragma region static field discovery

    std::vector<CSchemaClassInfo*> sample_class_bindings(const schema_handle& handle, std::size_t limit) {
        std::vector<CSchemaClassInfo*> out;
        for (CSchemaSystemTypeScope* scope : type_scopes(handle)) {
            if (out.size() >= limit) break;
            if (!is_scope_readable(scope)) continue;
            for (void* binding : hash_values(declared_classes_of(handle, scope))) {
                if (!core::is_readable(core::addr_of(binding), sizeof(CSchemaClassInfo))) continue;
                out.push_back(static_cast<CSchemaClassInfo*>(binding));
                if (out.size() >= limit) break;
            }
        }
        return out;
    }

    bool probe_static_fields(schema_handle& handle) {
        handle.offsets.statics = static_field_layout{};
        handle.offsets.is_statics_probed = true;
        const std::vector<CSchemaClassInfo*> bindings = sample_class_bindings(handle, detail::static_sample);
        if (bindings.size() < detail::static_needed) return false;

        core::logger::info("[ statics ] scoring static field layouts against " + std::to_string(bindings.size()) + " classes");
        handle.offsets.statics = detail::pick(detail::score_board(bindings));
        if (!handle.offsets.statics.is_found) { core::logger::info("[ statics ] no class binding carries static fields on this build -> classes.hh gets no statics namespace"); return false; }

        core::logger::success("[ statics ] layout found with " + std::to_string(handle.offsets.statics.confirmations) + " confirmations");
        return true;
    }

#pragma endregion
}
