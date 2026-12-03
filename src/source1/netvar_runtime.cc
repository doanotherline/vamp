#include "netvar_runtime.hh"
#include <core/log.hh>
#include <source1/sdk.hh>
#include <source1/netvars.hh>
#include <cstddef>

namespace source1 {
    namespace detail {
#pragma region atomics text

        inline constexpr std::string_view atomics = R"SDK(#pragma region math

    struct Vector2D {
        float x = 0.f;
        float y = 0.f;
    };

    struct Vector {
        float x = 0.f;
        float y = 0.f;
        float z = 0.f;

        [[nodiscard]] float& operator[](std::size_t index) noexcept { return (&x)[index]; }
        [[nodiscard]] float operator[](std::size_t index) const noexcept { return (&x)[index]; }
        [[nodiscard]] bool is_zero() const noexcept { return x == 0.f && y == 0.f && z == 0.f; }
    };

    struct QAngle {
        float x = 0.f;
        float y = 0.f;
        float z = 0.f;
    };

#pragma endregion

#pragma region handles

    struct CBaseHandle {
        std::uint32_t m_Index = 0xFFFFFFFF;

        [[nodiscard]] std::uint32_t entry() const noexcept { return m_Index & 0xFFF; }
        [[nodiscard]] std::uint32_t serial() const noexcept { return m_Index >> 12; }
        [[nodiscard]] bool is_valid() const noexcept { return m_Index != 0xFFFFFFFF; }
    };

#pragma endregion

#pragma region containers

    template <class T> struct CUtlVector {
        T* m_pMemory = nullptr;
        std::int32_t m_nAllocationCount = 0;
        std::int32_t m_nGrowSize = 0;
        std::int32_t m_Size = 0;
        T* m_pElements = nullptr;

        [[nodiscard]] std::int32_t size() const noexcept { return m_pMemory ? m_Size : 0; }
        [[nodiscard]] bool empty() const noexcept { return size() <= 0; }
        [[nodiscard]] T* data() const noexcept { return m_pMemory; }
        [[nodiscard]] T& operator[](std::size_t index) const noexcept { return element<T>(m_pMemory, index); }
        [[nodiscard]] stride_iterator<T> begin() const noexcept { return stride_at<T>(m_pMemory, 0); }
        [[nodiscard]] stride_iterator<T> end() const noexcept { return stride_at<T>(m_pMemory, static_cast<std::size_t>(size() > 0 ? size() : 0)); }
    };

#pragma endregion

)SDK";

#pragma endregion

#pragma region live lookup

        inline constexpr std::string_view live_body = R"SDK(        namespace detail {
#pragma region class list

            [[nodiscard]] inline bool is_name(std::string_view text) noexcept {
                if (text.empty()) return false;
                const char first = text.front();
                if (first != '_' && (first < 'A' || first > 'Z') && (first < 'a' || first > 'z')) return false;
                return std::all_of(text.begin(), text.end(), [](char letter) { return letter > 0x20 && letter < 0x7F; });
            }

            [[nodiscard]] inline bool is_table(reader& memory, std::uintptr_t table) noexcept {
                const std::int32_t count = memory.read<std::int32_t>(table + table_count);
                return count >= 0 && count <= prop_ceiling && is_name(memory.text(memory.read<std::uintptr_t>(table + table_name)));
            }

            [[nodiscard]] inline bool is_class(reader& memory, std::uintptr_t binding) noexcept {
                if (!is_name(memory.text(memory.read<std::uintptr_t>(binding + class_name)))) return false;
                return is_table(memory, memory.read<std::uintptr_t>(binding + class_table));
            }

            [[nodiscard]] inline bool is_class_list(reader& memory, std::uintptr_t head) noexcept {
                std::size_t count = 0;
                for (std::uintptr_t cursor = head; cursor && count < list_ceiling; cursor = memory.read<std::uintptr_t>(cursor + class_next), ++count)
                    if (!is_class(memory, cursor)) return false;
                return count > 0;
            }

            [[nodiscard]] inline std::uintptr_t getter_result(reader& memory, std::uintptr_t function) noexcept {
                if constexpr (sizeof(std::uintptr_t) == 8) {
                    if (memory.read<std::uint8_t>(function) != 0x48 || memory.read<std::uint8_t>(function + 1) != 0x8B || memory.read<std::uint8_t>(function + 2) != 0x05 || memory.read<std::uint8_t>(function + 7) != 0xC3) return 0;
                    const std::uintptr_t global = function + 7 + static_cast<std::uintptr_t>(static_cast<std::intptr_t>(memory.read<std::int32_t>(function + 3)));
                    return memory.read<std::uintptr_t>(global);
                }
                else {
                    if (memory.read<std::uint8_t>(function) != 0xA1 || memory.read<std::uint8_t>(function + 5) != 0xC3) return 0;
                    return memory.read<std::uintptr_t>(memory.read<std::uint32_t>(function + 1));
                }
            }

            [[nodiscard]] inline std::uintptr_t find_head(reader& memory, std::uintptr_t client) noexcept {
                const std::uintptr_t table = memory.read<std::uintptr_t>(client);
                for (std::size_t i = 0; table && i < vtable_span; ++i) {
                    const std::uintptr_t head = getter_result(memory, memory.read<std::uintptr_t>(table + i * sizeof(std::uintptr_t)));
                    if (head && is_class_list(memory, head)) return head;
                }
                return 0;
            }

#pragma endregion

#pragma region walk

            struct owner {
                std::uintptr_t table = 0;
                std::string_view name;
            };

            [[nodiscard]] inline std::string_view name_of(reader& memory, const std::vector<owner>& owners, std::uintptr_t table) {
                for (const owner& item : owners)
                    if (item.table == table) return item.name;
                return memory.text(memory.read<std::uintptr_t>(table + table_name));
            }

            [[nodiscard]] inline bool is_array_table(reader& memory, std::uintptr_t table) {
                if (memory.read<std::int32_t>(table + table_count) <= 0) return false;
                const std::string_view first = memory.text(memory.read<std::uintptr_t>(memory.read<std::uintptr_t>(table + table_props) + prop_name));
                return !first.empty() && std::all_of(first.begin(), first.end(), [](char letter) { return letter >= '0' && letter <= '9'; });
            }

            [[nodiscard]] inline std::uintptr_t vector_extra(reader& memory, std::uintptr_t table) {
                if (memory.read<std::int32_t>(table + table_count) <= 0) return 0;
                const std::uintptr_t length = memory.read<std::uintptr_t>(table + table_props);
                if (memory.read<std::int32_t>(length + prop_kind) != data_table_kind || memory.text(memory.read<std::uintptr_t>(length + prop_name)) != "lengthproxy") return 0;
                return memory.read<std::uintptr_t>(length + prop_extra);
            }

            inline void read_table(reader& memory, std::uintptr_t table, const std::vector<owner>& owners, std::vector<std::uintptr_t>& visited, std::vector<entry>& out);

            inline void read_props(reader& memory, std::uintptr_t table, std::string_view owner_name, const std::vector<owner>& owners, std::vector<std::uintptr_t>& visited, std::vector<entry>& out) {
                const std::int32_t count = memory.read<std::int32_t>(table + table_count);
                const std::uintptr_t props = memory.read<std::uintptr_t>(table + table_props);
                for (std::int32_t i = 0; i < count && i < prop_ceiling; ++i) {
                    const std::uintptr_t prop = props + static_cast<std::uintptr_t>(i) * prop_stride;
                    const std::string_view name = memory.text(memory.read<std::uintptr_t>(prop + prop_name));
                    if (name.empty() || memory.read<std::uint8_t>(prop + prop_inside_array)) continue;

                    std::int64_t at = memory.read<std::int32_t>(prop + prop_offset);
                    if (memory.read<std::int32_t>(prop + prop_kind) == data_table_kind) {
                        const std::uintptr_t child = memory.read<std::uintptr_t>(prop + prop_data_table);
                        if (!is_table(memory, child)) continue;
                        if (name == "baseclass") { read_table(memory, child, owners, visited, out); continue; }

                        if (const std::uintptr_t extra = vector_extra(memory, child)) {
                            at = memory.read<std::int32_t>(extra + extra_offset);
                            const std::uintptr_t element = memory.read<std::uintptr_t>(child + table_props) + prop_stride;
                            if (memory.read<std::int32_t>(child + table_count) > 1 && memory.read<std::int32_t>(element + prop_kind) == data_table_kind) read_table(memory, memory.read<std::uintptr_t>(element + prop_data_table), owners, visited, out);
                        }
                        else if (is_array_table(memory, child)) at += memory.read<std::int32_t>(memory.read<std::uintptr_t>(child + table_props) + prop_offset);
                        else if (!at) { read_props(memory, child, owner_name, owners, visited, out); continue; }
                        else read_table(memory, child, owners, visited, out);
                    }
                    out.push_back(entry{ key(module_name, owner_name, name), at });
                    out.push_back(entry{ key(owner_name, name), at });
                }
            }

            inline void read_table(reader& memory, std::uintptr_t table, const std::vector<owner>& owners, std::vector<std::uintptr_t>& visited, std::vector<entry>& out) {
                if (!is_table(memory, table) || std::find(visited.begin(), visited.end(), table) != visited.end()) return;
                visited.push_back(table);
                read_props(memory, table, name_of(memory, owners, table), owners, visited, out);
            }

#pragma endregion
        }

#pragma region attach

        [[nodiscard]] inline void* find_client() noexcept {
            HMODULE module = GetModuleHandleA(module_name);
            if (!module) return nullptr;
            using create_interface_fn = void* (*)(const char*, int*);
            const create_interface_fn create_interface = reinterpret_cast<create_interface_fn>(GetProcAddress(module, "CreateInterface"));
            if (!create_interface) return nullptr;
            if (void* client = create_interface(interface_name, nullptr)) return client;

            for (const char* name : interfaces)
                if (void* client = create_interface(name, nullptr)) return client;
            return nullptr;
        }

        inline std::size_t attach(void* client) noexcept {
            has_tried.store(true, std::memory_order_relaxed);
            if (!client) return 0;
            reader memory;
            const std::uintptr_t head = detail::find_head(memory, reinterpret_cast<std::uintptr_t>(client));
            if (!head) return 0;

            std::vector<detail::owner> owners;
            std::size_t count = 0;
            for (std::uintptr_t cursor = head; cursor && count < list_ceiling; cursor = memory.read<std::uintptr_t>(cursor + class_next), ++count)
                owners.push_back(detail::owner{ memory.read<std::uintptr_t>(cursor + class_table), memory.text(memory.read<std::uintptr_t>(cursor + class_name)) });

            std::vector<std::uintptr_t> visited;
            std::vector<entry> collected;
            for (const detail::owner& item : owners) detail::read_table(memory, item.table, owners, visited, collected);
            return publish(std::move(collected));
        }

        inline std::size_t attach() noexcept { return attach(find_client()); }

#pragma endregion
)SDK";

#pragma endregion

#pragma region atomic rules

        const std::vector<model::atomic_rule>& atomic_rules() {
            static const std::vector<model::atomic_rule> table = {
                { "Vector", "Vector", 0 },
                { "Vector2D", "Vector2D", 0 },
                { "QAngle", "QAngle", 0 },
                { "CBaseHandle", "CBaseHandle", 0 },
                { "CUtlVector", "CUtlVector", 1 }
            };
            return table;
        }

#pragma endregion

#pragma region layout constants

        model::live_constant number(const char* type, const char* name, std::uint64_t value) { return model::live_constant{ type, name, core::hex(value) }; }

        model::live_constant text(const char* name, const std::string& value) { return model::live_constant{ "const char*", name, "\"" + value + "\"" }; }

        template <std::size_t N> model::live_constant names(const char* name, const std::array<std::string_view, N>& values) {
            std::string list = "{ ";
            for (std::size_t i = 0; i < N; ++i) list += (i ? ", \"" : "\"") + std::string(values[i]) + "\"";
            return model::live_constant{ "std::array<const char*, " + std::to_string(N) + ">", name, list + " }" };
        }

#pragma endregion
    }

#pragma region generated runtime

    model::engine_runtime engine_runtime(const std::string& interface_name) {
        model::engine_runtime out;
        out.atomics = detail::atomics;
        out.rules = &detail::atomic_rules();
        out.live_body = detail::live_body;
        out.constants = {
            detail::text("module_name", std::string(home_scope)),
            detail::text("interface_name", interface_name.empty() ? std::string(update::source1::interfaces.front()) : interface_name),
            detail::names("interfaces", update::source1::interfaces),
            detail::number("std::size_t", "vtable_span", vtable_span),
            detail::number("std::size_t", "list_ceiling", list_ceiling),
            detail::number("std::int32_t", "prop_ceiling", static_cast<std::uint64_t>(prop_ceiling)),
            detail::number("std::ptrdiff_t", "class_name", offsetof(ClientClass, m_pNetworkName)),
            detail::number("std::ptrdiff_t", "class_table", offsetof(ClientClass, m_pRecvTable)),
            detail::number("std::ptrdiff_t", "class_next", offsetof(ClientClass, m_pNext)),
            detail::number("std::ptrdiff_t", "table_props", offsetof(RecvTable, m_pProps)),
            detail::number("std::ptrdiff_t", "table_count", offsetof(RecvTable, m_nProps)),
            detail::number("std::ptrdiff_t", "table_name", offsetof(RecvTable, m_pNetTableName)),
            detail::number("std::size_t", "prop_stride", sizeof(RecvProp)),
            detail::number("std::ptrdiff_t", "prop_name", offsetof(RecvProp, m_pVarName)),
            detail::number("std::ptrdiff_t", "prop_kind", offsetof(RecvProp, m_RecvType)),
            detail::number("std::ptrdiff_t", "prop_inside_array", offsetof(RecvProp, m_bInsideArray)),
            detail::number("std::ptrdiff_t", "prop_data_table", offsetof(RecvProp, m_pDataTable)),
            detail::number("std::ptrdiff_t", "prop_offset", offsetof(RecvProp, m_Offset)),
            detail::number("std::ptrdiff_t", "prop_extra", offsetof(RecvProp, m_pExtraData)),
            detail::number("std::ptrdiff_t", "extra_offset", offsetof(CRecvPropExtra_UtlVector, m_Offset)),
            detail::number("std::int32_t", "data_table_kind", static_cast<std::uint64_t>(prop_type::data_table))
        };
        return out;
    }

#pragma endregion
}
