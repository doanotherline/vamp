#pragma once
#include <string_view>

namespace gen {
    namespace runtime {
#pragma region includes

        inline constexpr std::string_view includes = R"SDK(#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <type_traits>
#include <vector>
#include <windows.h>
)SDK";

#pragma endregion

#pragma region prelude

        inline constexpr std::string_view prelude = R"SDK(#pragma region raw access

    template <class T> [[nodiscard]] inline T& at(void* self, std::ptrdiff_t offset) noexcept {
        return *reinterpret_cast<T*>(static_cast<std::byte*>(self) + offset);
    }

    template <class T> [[nodiscard]] inline const T& at(const void* self, std::ptrdiff_t offset) noexcept {
        return *reinterpret_cast<const T*>(static_cast<const std::byte*>(self) + offset);
    }

    [[nodiscard]] inline std::byte* bytes(void* self, std::ptrdiff_t offset = 0) noexcept {
        return static_cast<std::byte*>(self) + offset;
    }

    [[nodiscard]] inline const std::byte* bytes(const void* self, std::ptrdiff_t offset = 0) noexcept {
        return static_cast<const std::byte*>(self) + offset;
    }

#pragma endregion

#pragma region root

    struct schema_class {
        template <class T> [[nodiscard]] T* as() noexcept { return reinterpret_cast<T*>(this); }
        template <class T> [[nodiscard]] const T* as() const noexcept { return reinterpret_cast<const T*>(this); }
        [[nodiscard]] std::byte* raw(std::ptrdiff_t offset = 0) noexcept { return bytes(this, offset); }
        [[nodiscard]] const std::byte* raw(std::ptrdiff_t offset = 0) const noexcept { return bytes(this, offset); }
    };

    template <class T, class U> [[nodiscard]] inline T* cast(U* value) noexcept { return reinterpret_cast<T*>(value); }

#pragma endregion

#pragma region live offsets

    namespace live {
        struct entry {
            std::uint64_t key = 0;
            std::int64_t value = 0;
        };

        inline constexpr std::int64_t ambiguous = -0x7FFFFFFFFFFFFFFF - 1;

        struct table {
            const entry* entries = nullptr;
            std::size_t count = 0;
            std::uint32_t generation = 0;

            [[nodiscard]] std::int64_t find(std::uint64_t key, std::int64_t baked) const noexcept {
                std::size_t low = 0;
                std::size_t high = count;
                while (low < high) {
                    const std::size_t middle = low + (high - low) / 2;
                    if (entries[middle].key < key) low = middle + 1;
                    else high = middle;
                }
                if (low == count || entries[low].key != key || entries[low].value == ambiguous) return baked;
                return entries[low].value;
            }
        };

        inline std::atomic<const table*> current{ nullptr };
        inline std::atomic<bool> has_tried{ false };

        inline std::size_t attach() noexcept;

        [[nodiscard]] constexpr std::uint64_t key(std::string_view scope, std::string_view owner, std::string_view member) noexcept {
            std::uint64_t hash = 0xCBF29CE484222325ull;
            for (char letter : scope) hash = (hash ^ static_cast<std::uint8_t>(letter)) * 0x100000001B3ull;
            hash = (hash ^ 0x2Fu) * 0x100000001B3ull;
            for (char letter : owner) hash = (hash ^ static_cast<std::uint8_t>(letter)) * 0x100000001B3ull;
            hash = (hash ^ 0x2Eu) * 0x100000001B3ull;
            for (char letter : member) hash = (hash ^ static_cast<std::uint8_t>(letter)) * 0x100000001B3ull;
            return hash;
        }

        [[nodiscard]] constexpr std::uint64_t key(std::string_view owner, std::string_view member) noexcept { return key(std::string_view{}, owner, member); }

        [[nodiscard]] inline const table* first_use() noexcept {
            if (has_tried.load(std::memory_order_relaxed) || has_tried.exchange(true)) return current.load(std::memory_order_acquire);
            attach();
            return current.load(std::memory_order_acquire);
        }

        template <std::uint64_t Key> inline std::atomic<std::uint64_t> remembered{ 0 };

        template <std::uint64_t Scoped, std::uint64_t Any> [[nodiscard]] inline std::ptrdiff_t offset(std::ptrdiff_t baked) noexcept {
            const table* known = current.load(std::memory_order_acquire);
            if (!known) known = first_use();
            if (!known) return baked;
            const std::uint64_t cached = remembered<Scoped>.load(std::memory_order_relaxed);
            if ((cached >> 32) == known->generation) return static_cast<std::int32_t>(static_cast<std::uint32_t>(cached));

            const std::int64_t found = known->find(Scoped, known->find(Any, baked));
            remembered<Scoped>.store((static_cast<std::uint64_t>(known->generation) << 32) | static_cast<std::uint32_t>(found), std::memory_order_relaxed);
            return static_cast<std::ptrdiff_t>(found);
        }

        template <class T> [[nodiscard]] inline std::size_t size_of() noexcept {
            return static_cast<std::size_t>(offset<key(T::schema_scope, T::schema_class_name, std::string_view{}), key(T::schema_class_name, std::string_view{})>(static_cast<std::ptrdiff_t>(T::schema_size)));
        }

        [[nodiscard]] inline bool is_attached() noexcept { return current.load(std::memory_order_acquire) != nullptr; }
    }

#pragma endregion

#pragma region live publishing

    namespace live {
        inline constexpr std::uintptr_t user_ceiling = static_cast<std::uintptr_t>(sizeof(std::uintptr_t) == 8 ? 0x7FFFFFFF0000ull : 0xFFFF0000ull);

        struct reader {
            std::uintptr_t floor = 0;
            std::uintptr_t ceiling = 0;

            [[nodiscard]] bool is_readable(std::uintptr_t at, std::size_t size) noexcept {
                if (at < 0x10000 || at >= user_ceiling || size > user_ceiling - at) return false;
                if (at >= floor && at + size <= ceiling) return true;

                MEMORY_BASIC_INFORMATION region{};
                if (!VirtualQuery(reinterpret_cast<const void*>(at), &region, sizeof(region))) return false;
                const DWORD readable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
                if (region.State != MEM_COMMIT || (region.Protect & PAGE_GUARD) || !(region.Protect & readable)) return false;

                const std::uintptr_t start = reinterpret_cast<std::uintptr_t>(region.BaseAddress);
                const std::uintptr_t end = start + region.RegionSize;
                if (at + size > end) return false;
                floor = start;
                ceiling = end;
                return true;
            }

            template <class T> [[nodiscard]] T read(std::uintptr_t at) noexcept {
                if (!is_readable(at, sizeof(T))) return T{};
                return *reinterpret_cast<const T*>(at);
            }

            [[nodiscard]] std::string_view text(std::uintptr_t at) noexcept {
                for (std::size_t length = 0; length < 256; ++length) {
                    if (!is_readable(at + length, 1)) return std::string_view{};
                    if (!reinterpret_cast<const char*>(at)[length]) return std::string_view(reinterpret_cast<const char*>(at), length);
                }
                return std::string_view{};
            }
        };

#pragma endregion

        inline std::atomic<std::uint32_t> generations{ 0 };

        inline std::size_t publish(std::vector<entry> found) {
            if (found.empty()) return 0;
            std::sort(found.begin(), found.end(), [](const entry& a, const entry& b) { return a.key < b.key; });
            std::vector<entry> settled;
            settled.reserve(found.size());
            for (const entry& item : found) {
                if (settled.empty() || settled.back().key != item.key) { settled.push_back(item); continue; }
                if (settled.back().value != item.value) settled.back().value = ambiguous;
            }

            entry* kept = new entry[settled.size()];
            std::copy(settled.begin(), settled.end(), kept);
            current.store(new table{ kept, settled.size(), generations.fetch_add(1) + 1 }, std::memory_order_release);
            return settled.size();
        }
    }

#pragma endregion

#pragma region element stride

    template <class T> [[nodiscard]] inline std::size_t stride_of() noexcept {
        if constexpr (std::is_base_of_v<schema_class, T>) return live::size_of<T>();
        else return sizeof(T);
    }

    template <class T> struct stride_iterator {
        std::byte* cursor = nullptr;
        std::size_t step = 0;

        [[nodiscard]] T& operator*() const noexcept { return *reinterpret_cast<T*>(cursor); }
        [[nodiscard]] T* operator->() const noexcept { return reinterpret_cast<T*>(cursor); }
        stride_iterator& operator++() noexcept { cursor += step; return *this; }
        [[nodiscard]] bool operator==(const stride_iterator& other) const noexcept { return cursor == other.cursor; }
        [[nodiscard]] bool operator!=(const stride_iterator& other) const noexcept { return cursor != other.cursor; }
    };

    template <class T> [[nodiscard]] inline T& element(void* origin, std::size_t index) noexcept {
        return at<T>(origin, static_cast<std::ptrdiff_t>(index * stride_of<T>()));
    }

    template <class T> [[nodiscard]] inline stride_iterator<T> stride_at(void* origin, std::size_t index) noexcept {
        return stride_iterator<T>{ bytes(origin, static_cast<std::ptrdiff_t>(index * stride_of<T>())), stride_of<T>() };
    }

#pragma endregion

#pragma region opaque storage

    template <std::size_t Size> struct opaque {
        static constexpr std::size_t schema_size = Size;
        std::byte storage[Size];

        [[nodiscard]] std::byte* data() noexcept { return storage; }
        [[nodiscard]] const std::byte* data() const noexcept { return storage; }
        template <class T> [[nodiscard]] T& as() noexcept { return *reinterpret_cast<T*>(storage); }
        template <class T> [[nodiscard]] const T& as() const noexcept { return *reinterpret_cast<const T*>(storage); }
    };

#pragma endregion

#pragma region array view

    template <class T, std::size_t Count> struct array_ref {
        void* origin = nullptr;

        static constexpr std::size_t count = Count;
        [[nodiscard]] static constexpr std::size_t size() noexcept { return Count; }
        [[nodiscard]] T* data() const noexcept { return reinterpret_cast<T*>(origin); }
        [[nodiscard]] T& operator[](std::size_t index) const noexcept { return element<T>(origin, index); }
        [[nodiscard]] stride_iterator<T> begin() const noexcept { return stride_at<T>(origin, 0); }
        [[nodiscard]] stride_iterator<T> end() const noexcept { return stride_at<T>(origin, Count); }
        [[nodiscard]] explicit operator bool() const noexcept { return origin != nullptr; }
    };

#pragma endregion

#pragma region bit field view

    template <class T, std::size_t Bits> struct bit_ref {
        std::byte* origin = nullptr;
        std::size_t first = 0;

        [[nodiscard]] T get() const noexcept {
            std::uint64_t raw = 0;
            for (std::size_t i = 0; i < Bits; ++i) {
                std::size_t index = first + i;
                auto unit = static_cast<std::uint8_t>(origin[index >> 3]);
                raw |= static_cast<std::uint64_t>((unit >> (index & 7)) & 1u) << i;
            }
            if constexpr (std::is_integral_v<T> && std::is_signed_v<T>) {
                if (Bits < 64 && (raw >> (Bits - 1)) & 1u) raw |= ~((static_cast<std::uint64_t>(1) << Bits) - 1);
                return static_cast<T>(static_cast<std::int64_t>(raw));
            }
            else {
                return static_cast<T>(raw);
            }
        }

        void set(T value) const noexcept {
            auto raw = static_cast<std::uint64_t>(value);
            for (std::size_t i = 0; i < Bits; ++i) {
                std::size_t index = first + i;
                auto& unit = reinterpret_cast<std::uint8_t&>(origin[index >> 3]);
                auto mask = static_cast<std::uint8_t>(1u << (index & 7));
                unit = static_cast<std::uint8_t>(((raw >> i) & 1u) ? (unit | mask) : (unit & static_cast<std::uint8_t>(~mask)));
            }
        }

        [[nodiscard]] operator T() const noexcept { return get(); }
        const bit_ref& operator=(T value) const noexcept { set(value); return *this; }
    };

#pragma endregion

#pragma region accessor builders

    template <class T> [[nodiscard]] inline T& field(void* self, std::ptrdiff_t offset) noexcept { return at<T>(self, offset); }
    template <class T> [[nodiscard]] inline const T& field(const void* self, std::ptrdiff_t offset) noexcept { return at<T>(self, offset); }

    template <class T, std::size_t Count> [[nodiscard]] inline array_ref<T, Count> field_array(void* self, std::ptrdiff_t offset) noexcept {
        return array_ref<T, Count>{ bytes(self, offset) };
    }

    template <class T, std::size_t Bits> [[nodiscard]] inline bit_ref<T, Bits> field_bits(void* self, std::ptrdiff_t offset, std::size_t bit) noexcept {
        return bit_ref<T, Bits>{ bytes(self, offset), bit };
    }

#pragma endregion

#pragma region static slots

    template <class T> struct static_slot {
        const char* module = nullptr;
        std::ptrdiff_t rva = 0;

        [[nodiscard]] constexpr bool located() const noexcept { return module && *module && rva != 0; }
    };

    template <class T> [[nodiscard]] inline T& static_field(void* module_base, const static_slot<T>& slot) noexcept {
        return at<T>(module_base, slot.rva);
    }

    [[nodiscard]] inline void* module_base(const char* name) noexcept {
        if (!name || !*name) return nullptr;
        return reinterpret_cast<void*>(GetModuleHandleA(name));
    }

    template <class T> [[nodiscard]] inline void* module_base(const static_slot<T>& slot) noexcept {
        return module_base(slot.module);
    }

    template <class T> [[nodiscard]] inline T* resolve(const static_slot<T>& slot) noexcept {
        if (!slot.located()) return nullptr;
        void* base = module_base(slot.module);
        return base ? reinterpret_cast<T*>(bytes(base, slot.rva)) : nullptr;
    }

    template <class T> [[nodiscard]] inline T read_static(const static_slot<T>& slot, T fallback = T{}) noexcept {
        T* found = resolve(slot);
        return found ? *found : fallback;
    }

#pragma endregion

#pragma region annotations

    struct annotation {
        std::string_view name;
        std::string_view value;

        [[nodiscard]] constexpr bool has_value() const noexcept { return !value.empty(); }
    };

    template <std::size_t Count>
    [[nodiscard]] constexpr const annotation* find_annotation(const annotation (&list)[Count], std::string_view name) noexcept {
        for (std::size_t i = 0; i < Count; ++i)
            if (list[i].name == name) return &list[i];
        return nullptr;
    }

    template <std::size_t Count>
    [[nodiscard]] constexpr bool has_annotation(const annotation (&list)[Count], std::string_view name) noexcept {
        return find_annotation(list, name) != nullptr;
    }

    template <std::size_t Count>
    [[nodiscard]] constexpr std::string_view annotation_value(const annotation (&list)[Count], std::string_view name) noexcept {
        const annotation* found = find_annotation(list, name);
        return found ? found->value : std::string_view{};
    }

#pragma endregion

)SDK";

#pragma endregion
    }
}
