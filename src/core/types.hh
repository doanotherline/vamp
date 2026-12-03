#pragma once
#include <cstddef>
#include <cstdint>

namespace core {
#pragma region aliases

    using address = std::uintptr_t;
    using byte = std::uint8_t;

#pragma endregion

#pragma region access

    template <class T> [[nodiscard]] inline T* ptr_at(address base, std::ptrdiff_t delta = 0) noexcept { return reinterpret_cast<T*>(base + delta); }

    template <class T> [[nodiscard]] inline address addr_of(T* value) noexcept { return reinterpret_cast<address>(value); }

    [[nodiscard]] inline address vtable_of(const void* instance) noexcept { return instance ? *reinterpret_cast<const address*>(instance) : 0; }

#pragma endregion
}
