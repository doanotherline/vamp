#include "runtime.hh"
#include <core/log.hh>
#include <source2/reading.hh>
#include <update.hxx>
#include <cstddef>

namespace source2 {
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

    struct Vector4D {
        float x = 0.f;
        float y = 0.f;
        float z = 0.f;
        float w = 0.f;
    };

    struct QAngle {
        float x = 0.f;
        float y = 0.f;
        float z = 0.f;
    };

    using RotationVector = QAngle;

    struct Quaternion {
        float x = 0.f;
        float y = 0.f;
        float z = 0.f;
        float w = 1.f;
    };

    struct CTransform {
        Vector4D position;
        Quaternion orientation;
    };

    struct Color {
        std::uint8_t r = 0;
        std::uint8_t g = 0;
        std::uint8_t b = 0;
        std::uint8_t a = 255;
    };

#pragma endregion

#pragma region handles

    struct CEntityHandle {
        std::uint32_t m_Index = 0xFFFFFFFF;

        [[nodiscard]] std::uint32_t entry() const noexcept { return m_Index & 0x7FFF; }
        [[nodiscard]] std::uint32_t serial() const noexcept { return m_Index >> 15; }
        [[nodiscard]] bool is_valid() const noexcept { return m_Index != 0xFFFFFFFF; }
    };

    template <class T> struct CHandle {
        std::uint32_t m_Index = 0xFFFFFFFF;

        [[nodiscard]] std::uint32_t entry() const noexcept { return m_Index & 0x7FFF; }
        [[nodiscard]] std::uint32_t serial() const noexcept { return m_Index >> 15; }
        [[nodiscard]] bool is_valid() const noexcept { return m_Index != 0xFFFFFFFF; }
    };

    template <class T> struct CStrongHandle {
        void* m_pBinding = nullptr;
        [[nodiscard]] bool is_valid() const noexcept { return m_pBinding != nullptr; }
    };

    template <class T> using CStrongHandleCopyable = CStrongHandle<T>;
    template <class T> using CWeakHandle = CStrongHandle<T>;
    template <class T> using CResourcePointer = CStrongHandle<T>;

#pragma endregion

#pragma region strings

    struct CUtlString {
        char* m_pString = nullptr;
        [[nodiscard]] const char* c_str() const noexcept { return m_pString ? m_pString : ""; }
        [[nodiscard]] bool empty() const noexcept { return !m_pString || !*m_pString; }
    };

    struct CUtlSymbolLarge {
        const char* m_pString = nullptr;
        [[nodiscard]] const char* c_str() const noexcept { return m_pString ? m_pString : ""; }
        [[nodiscard]] bool empty() const noexcept { return !m_pString || !*m_pString; }
    };

    using CGlobalSymbol = CUtlSymbolLarge;

    template <class T> struct CResourceNameTyped {
        CUtlString m_Name;
        [[nodiscard]] const char* c_str() const noexcept { return m_Name.c_str(); }
    };

#pragma endregion

#pragma region vectors

    template <class T> struct CUtlVector {
        std::uint32_t m_Size = 0;
        std::uint8_t m_unPad04[4]{};
        T* m_pElements = nullptr;
        std::uint8_t m_unPad10[8]{};

        [[nodiscard]] std::uint32_t size() const noexcept { return m_pElements ? m_Size : 0u; }
        [[nodiscard]] bool empty() const noexcept { return size() == 0; }
        [[nodiscard]] T* data() const noexcept { return m_pElements; }
        [[nodiscard]] T& operator[](std::size_t index) const noexcept { return element<T>(m_pElements, index); }
        [[nodiscard]] stride_iterator<T> begin() const noexcept { return stride_at<T>(m_pElements, 0); }
        [[nodiscard]] stride_iterator<T> end() const noexcept { return stride_at<T>(m_pElements, size()); }
    };

    template <class T> struct CUtlLeanVector {
        std::int32_t m_nCount = 0;
        std::int32_t m_nAllocated = 0;
        T* m_pElements = nullptr;

        [[nodiscard]] std::int32_t size() const noexcept { return m_pElements ? m_nCount : 0; }
        [[nodiscard]] T* data() const noexcept { return m_pElements; }
        [[nodiscard]] T& operator[](std::size_t index) const noexcept { return element<T>(m_pElements, index); }
        [[nodiscard]] stride_iterator<T> begin() const noexcept { return stride_at<T>(m_pElements, 0); }
        [[nodiscard]] stride_iterator<T> end() const noexcept { return stride_at<T>(m_pElements, static_cast<std::size_t>(size())); }
    };

    template <class T> using CNetworkUtlVectorBase = CUtlVector<T>;
    template <class T> using CUtlVectorEmbeddedNetworkVar = CUtlVector<T>;
    template <class T> using CCopyableUtlVector = CUtlVector<T>;
    template <class T> using CUtlVectorFixedGrowable = CUtlVector<T>;

#pragma endregion

#pragma region tokens and tagged scalars

    struct CUtlStringToken {
        std::uint32_t m_nHashCode = 0;
        [[nodiscard]] bool empty() const noexcept { return m_nHashCode == 0; }
    };

    struct CSoundEventName {
        CUtlString m_Name;
        [[nodiscard]] const char* c_str() const noexcept { return m_Name.c_str(); }
    };

    struct VectorWS {
        float x = 0.f;
        float y = 0.f;
        float z = 0.f;

        [[nodiscard]] Vector& world() noexcept { return *reinterpret_cast<Vector*>(this); }
        [[nodiscard]] const Vector& world() const noexcept { return *reinterpret_cast<const Vector*>(this); }
    };

    using VectorAligned = Vector4D;

    template <class T> struct CEmbeddedSubclass {
        T* m_pInstance = nullptr;
        CUtlStringToken m_SubclassID;
        std::uint32_t m_unPad0c = 0;

        [[nodiscard]] T* get() const noexcept { return m_pInstance; }
        [[nodiscard]] explicit operator bool() const noexcept { return m_pInstance != nullptr; }
    };

    template <class T> struct CSubclassName {
        CUtlStringToken m_SubclassID;
    };

#pragma endregion

)SDK";

#pragma endregion

#pragma region live lookup

        inline constexpr std::string_view live_body = R"SDK(        namespace detail {
#pragma region layout checks

            inline constexpr std::string_view global_name = "!GlobalTypes";
            inline constexpr std::ptrdiff_t system_span = 0x800;
            inline constexpr std::ptrdiff_t scope_span = 0x2000;
            inline constexpr std::ptrdiff_t global_span = 0x400;

            struct shape {
                std::ptrdiff_t type_scopes = live::type_scopes;
                std::ptrdiff_t declared_classes = live::declared_classes;
                std::ptrdiff_t global_scope = live::global_scope;
                std::ptrdiff_t class_shift = 0;
            };

            [[nodiscard]] inline bool is_name(std::string_view text) noexcept {
                if (text.empty()) return false;
                const char first = text.front();
                if (first != '_' && (first < 'A' || first > 'Z') && (first < 'a' || first > 'z')) return false;
                return std::all_of(text.begin(), text.end(), [](char letter) { return letter > 0x20 && letter < 0x7F; });
            }

            [[nodiscard]] inline std::string_view scope_name_of(reader& memory, std::uintptr_t scope) noexcept { return memory.text(scope + scope_name); }

            [[nodiscard]] inline bool is_scope(reader& memory, std::uintptr_t scope) noexcept {
                const std::string_view name = scope_name_of(memory, scope);
                return name == global_name || (name.size() > 4 && name.substr(name.size() - 4) == ".dll");
            }

            [[nodiscard]] inline bool is_global(reader& memory, std::uintptr_t scope) noexcept { return scope && scope_name_of(memory, scope) == global_name; }

            [[nodiscard]] inline bool is_class(reader& memory, std::uintptr_t binding, const shape& found) noexcept {
                if (!is_name(memory.text(memory.read<std::uintptr_t>(binding + class_name)))) return false;
                const std::uint32_t size = memory.read<std::uint32_t>(binding + class_size + found.class_shift);
                const std::uint16_t count = memory.read<std::uint16_t>(binding + class_field_count + found.class_shift);
                if (!size || size > 0x1000000 || !count || count > 0x2000) return false;

                const std::uintptr_t fields = memory.read<std::uintptr_t>(binding + class_fields + found.class_shift);
                if (!is_name(memory.text(memory.read<std::uintptr_t>(fields + field_name)))) return false;
                const std::int32_t first = memory.read<std::int32_t>(fields + field_offset);
                return first >= 0 && static_cast<std::uint32_t>(first) < size;
            }

            template <class Visit> inline void each_binding(reader& memory, std::uintptr_t hash, Visit&& visit) {
                for (std::size_t i = 0; i < bucket_count; ++i) {
                    const std::uintptr_t bucket = hash + hash_buckets + i * bucket_stride;
                    for (std::ptrdiff_t head : { bucket_uncommitted, bucket_first }) {
                        std::uintptr_t cursor = memory.read<std::uintptr_t>(bucket + head);
                        for (std::size_t hops = 0; cursor && hops < chain_ceiling; ++hops) {
                            visit(memory.read<std::uintptr_t>(cursor + entry_data));
                            cursor = memory.read<std::uintptr_t>(cursor + entry_next);
                        }
                    }
                }
            }

            [[nodiscard]] inline std::size_t score(reader& memory, std::uintptr_t scope, const shape& found) {
                std::size_t hits = 0;
                each_binding(memory, scope + found.declared_classes, [&](std::uintptr_t binding) { if (is_class(memory, binding, found)) ++hits; });
                return hits;
            }

#pragma endregion

#pragma region layout search

            [[nodiscard]] inline std::vector<std::uintptr_t> scope_list(reader& memory, std::uintptr_t system, std::ptrdiff_t at) {
                std::vector<std::uintptr_t> out;
                const std::uint32_t count = memory.read<std::uint32_t>(system + at);
                const std::uintptr_t elements = memory.read<std::uintptr_t>(system + at + 8);
                if (!count || count > scope_ceiling) return out;

                for (std::uint32_t i = 0; i < count; ++i) {
                    const std::uintptr_t scope = memory.read<std::uintptr_t>(elements + i * sizeof(std::uintptr_t));
                    if (!scope) continue;
                    if (!is_scope(memory, scope)) return std::vector<std::uintptr_t>{};
                    if (std::find(out.begin(), out.end(), scope) == out.end()) out.push_back(scope);
                }
                return out;
            }

            [[nodiscard]] inline std::vector<std::uintptr_t> find_scopes(reader& memory, std::uintptr_t system, shape& found) {
                std::vector<std::uintptr_t> out = scope_list(memory, system, found.type_scopes);
                for (std::ptrdiff_t at = 0; out.empty() && at < system_span; at += 8) {
                    out = scope_list(memory, system, at);
                    if (!out.empty()) found.type_scopes = at;
                }
                return out;
            }

            [[nodiscard]] inline std::uintptr_t global_of(reader& memory, std::uintptr_t scope, shape& found) {
                const std::uintptr_t baked = memory.read<std::uintptr_t>(scope + found.global_scope);
                if (is_global(memory, baked)) return baked;

                for (std::ptrdiff_t at = 0; at < global_span; at += 8) {
                    const std::uintptr_t candidate = memory.read<std::uintptr_t>(scope + at);
                    if (!is_global(memory, candidate)) continue;
                    found.global_scope = at;
                    return candidate;
                }
                return 0;
            }

            inline void add_global(reader& memory, std::vector<std::uintptr_t>& scopes, shape& found) {
                if (std::any_of(scopes.begin(), scopes.end(), [&](std::uintptr_t scope) { return is_global(memory, scope); })) return;
                for (std::size_t i = 0; i < scopes.size(); ++i) {
                    const std::uintptr_t shared = global_of(memory, scopes[i], found);
                    if (!shared) continue;
                    scopes.push_back(shared);
                    return;
                }
            }

            [[nodiscard]] inline bool settle_shape(reader& memory, const std::vector<std::uintptr_t>& scopes, shape& found) {
                for (std::uintptr_t scope : scopes)
                    if (score(memory, scope, found)) return true;

                const auto client = std::find_if(scopes.begin(), scopes.end(), [&](std::uintptr_t scope) { return scope_name_of(memory, scope) == "client.dll"; });
                const std::uintptr_t probe = client != scopes.end() ? *client : scopes.front();
                std::size_t best = 0;
                shape winner = found;
                for (std::ptrdiff_t shift : { 0, 8, -8, 16, -16 }) {
                    shape trial = found;
                    trial.class_shift = shift;
                    for (std::ptrdiff_t at = 0; at < scope_span; at += 8) {
                        trial.declared_classes = at;
                        const std::size_t hits = score(memory, probe, trial);
                        if (hits <= best) continue;
                        best = hits;
                        winner = trial;
                    }
                }
                if (!best) return false;
                found = winner;
                return true;
            }

#pragma endregion

#pragma region walk

            inline void read_class(reader& memory, std::uintptr_t binding, std::string_view home, const shape& found, std::vector<entry>& out) {
                const std::string_view owner = memory.text(memory.read<std::uintptr_t>(binding + class_name));
                if (!is_name(owner)) return;

                const std::int64_t size = memory.read<std::uint32_t>(binding + class_size + found.class_shift);
                out.push_back(entry{ key(home, owner, std::string_view{}), size });
                out.push_back(entry{ key(owner, std::string_view{}), size });
                const std::uint16_t count = memory.read<std::uint16_t>(binding + class_field_count + found.class_shift);
                const std::uintptr_t fields = memory.read<std::uintptr_t>(binding + class_fields + found.class_shift);
                for (std::uint16_t i = 0; i < count; ++i) {
                    const std::uintptr_t field = fields + i * field_stride;
                    const std::string_view name = memory.text(memory.read<std::uintptr_t>(field + field_name));
                    if (name.empty()) continue;
                    const std::int64_t at = memory.read<std::int32_t>(field + field_offset);
                    out.push_back(entry{ key(home, owner, name), at });
                    out.push_back(entry{ key(owner, name), at });
                }
            }

            inline void read_scope(reader& memory, std::uintptr_t scope, const shape& found, std::vector<entry>& out) {
                const std::string_view home = scope_name_of(memory, scope);
                each_binding(memory, scope + found.declared_classes, [&](std::uintptr_t binding) { read_class(memory, binding, home, found, out); });
            }

#pragma endregion
        }

#pragma region attach

        [[nodiscard]] inline void* find_system() noexcept {
            HMODULE module = GetModuleHandleA(module_name);
            if (!module) return nullptr;
            using create_interface_fn = void* (*)(const char*, int*);
            const create_interface_fn create_interface = reinterpret_cast<create_interface_fn>(GetProcAddress(module, "CreateInterface"));
            if (!create_interface) return nullptr;
            if (void* system = create_interface(interface_name, nullptr)) return system;

            for (const char* name : interfaces)
                if (void* system = create_interface(name, nullptr)) return system;
            return nullptr;
        }

        inline std::size_t attach(void* system) noexcept {
            has_tried.store(true, std::memory_order_relaxed);
            if (!system) return 0;
            reader memory;
            detail::shape found;
            std::vector<std::uintptr_t> scopes = detail::find_scopes(memory, reinterpret_cast<std::uintptr_t>(system), found);
            if (scopes.empty()) return 0;
            detail::add_global(memory, scopes, found);
            if (!detail::settle_shape(memory, scopes, found)) return 0;

            std::vector<entry> collected;
            for (std::uintptr_t scope : scopes) detail::read_scope(memory, scope, found, collected);
            return publish(std::move(collected));
        }

        inline std::size_t attach() noexcept { return attach(find_system()); }

#pragma endregion
)SDK";

#pragma endregion

#pragma region atomic rules

        const std::vector<model::atomic_rule>& atomic_rules() {
            static const std::vector<model::atomic_rule> table = {
                { "CUtlVector", "CUtlVector", 1 },
                { "CNetworkUtlVectorBase", "CNetworkUtlVectorBase", 1 },
                { "CUtlVectorEmbeddedNetworkVar", "CUtlVectorEmbeddedNetworkVar", 1 },
                { "CCopyableUtlVector", "CCopyableUtlVector", 1 },
                { "CUtlVectorFixedGrowable", "CUtlVectorFixedGrowable", 1 },
                { "CHandle", "CHandle", 1 },
                { "CStrongHandle", "CStrongHandle", 1 },
                { "CStrongHandleCopyable", "CStrongHandleCopyable", 1 },
                { "CWeakHandle", "CWeakHandle", 1 },
                { "CResourcePointer", "CResourcePointer", 1 },
                { "CResourceNameTyped", "CResourceNameTyped", 1 },
                { "CEntityHandle", "CEntityHandle", 0 },
                { "CUtlString", "CUtlString", 0 },
                { "CUtlSymbolLarge", "CUtlSymbolLarge", 0 },
                { "CGlobalSymbol", "CGlobalSymbol", 0 },
                { "Vector", "Vector", 0 },
                { "Vector2D", "Vector2D", 0 },
                { "Vector4D", "Vector4D", 0 },
                { "QAngle", "QAngle", 0 },
                { "Quaternion", "Quaternion", 0 },
                { "RotationVector", "RotationVector", 0 },
                { "Color", "Color", 0 },
                { "CTransform", "CTransform", 0 },
                { "CUtlLeanVector", "CUtlLeanVector", 1 },
                { "CUtlLeanVectorFixedGrowable", "CUtlLeanVector", 1 },
                { "CUtlStringToken", "CUtlStringToken", 0 },
                { "CSoundEventName", "CSoundEventName", 0 },
                { "VectorWS", "VectorWS", 0 },
                { "VectorAligned", "VectorAligned", 0 },
                { "CEmbeddedSubclass", "CEmbeddedSubclass", 1 },
                { "CSubclassName", "CSubclassName", 1 }
            };
            return table;
        }

#pragma endregion

#pragma region layout constants

        model::live_constant number(const char* type, const char* name, std::uint64_t value) { return model::live_constant{ type, name, core::hex(value) }; }

        model::live_constant text(const char* name, const char* value) { return model::live_constant{ "const char*", name, std::string("\"") + value + "\"" }; }

        template <std::size_t N> model::live_constant names(const char* name, const std::array<std::string_view, N>& values) {
            std::string list = "{ ";
            for (std::size_t i = 0; i < N; ++i) list += (i ? ", \"" : "\"") + std::string(values[i]) + "\"";
            return model::live_constant{ "std::array<const char*, " + std::to_string(N) + ">", name, list + " }" };
        }

#pragma endregion
    }

#pragma region generated runtime

    model::engine_runtime engine_runtime(const layout_offsets& layout) {
        model::engine_runtime out;
        out.atomics = detail::atomics;
        out.rules = &detail::atomic_rules();
        out.live_body = detail::live_body;
        out.constants = {
            detail::text("module_name", update::source2::module_name.data()),
            detail::text("interface_name", update::source2::interfaces.front().data()),
            detail::names("interfaces", update::source2::interfaces),
            detail::number("std::ptrdiff_t", "type_scopes", static_cast<std::uint64_t>(layout.type_scopes)),
            detail::number("std::ptrdiff_t", "declared_classes", static_cast<std::uint64_t>(layout.declared_classes)),
            detail::number("std::ptrdiff_t", "scope_name", scope_name),
            detail::number("std::ptrdiff_t", "global_scope", scope_global),
            detail::number("std::uint32_t", "scope_ceiling", scope_count_ceiling),
            detail::number("std::ptrdiff_t", "hash_buckets", offsetof(CUtlTSHash, m_aBuckets)),
            detail::number("std::size_t", "bucket_count", tshash_bucket_count),
            detail::number("std::size_t", "bucket_stride", sizeof(tshash_bucket)),
            detail::number("std::ptrdiff_t", "bucket_first", offsetof(tshash_bucket, m_pFirst)),
            detail::number("std::ptrdiff_t", "bucket_uncommitted", offsetof(tshash_bucket, m_pFirstUncommitted)),
            detail::number("std::ptrdiff_t", "entry_next", offsetof(tshash_entry, m_pNext)),
            detail::number("std::ptrdiff_t", "entry_data", offsetof(tshash_entry, m_pData)),
            detail::number("std::size_t", "chain_ceiling", chain_ceiling),
            detail::number("std::ptrdiff_t", "class_name", offsetof(CSchemaClassInfo, m_pszName)),
            detail::number("std::ptrdiff_t", "class_size", offsetof(CSchemaClassInfo, m_nSize)),
            detail::number("std::ptrdiff_t", "class_field_count", offsetof(CSchemaClassInfo, m_nFieldCount)),
            detail::number("std::ptrdiff_t", "class_fields", offsetof(CSchemaClassInfo, m_pFields)),
            detail::number("std::size_t", "field_stride", sizeof(CSchemaClassFieldData)),
            detail::number("std::ptrdiff_t", "field_name", offsetof(CSchemaClassFieldData, m_pszName)),
            detail::number("std::ptrdiff_t", "field_offset", offsetof(CSchemaClassFieldData, m_nSingleInheritanceOffset))
        };
        return out;
    }

#pragma endregion
}
