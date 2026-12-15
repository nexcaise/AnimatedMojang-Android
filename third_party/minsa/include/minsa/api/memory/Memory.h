#pragma once

#include "minsa/api/Global.h"

namespace minsa::memory {

using Address = std::uintptr_t;
using FuncPtr = void*;

/// Which segments of a module a signature scan looks at. Combine with `|`.
enum class Scan : uint32 {
    Executable  = 1u << 0,
    ReadOnly    = 1u << 1,
    Writable    = 1u << 2,
    AllReadable = Executable | ReadOnly | Writable,
};

[[nodiscard]] constexpr Scan operator|(Scan lhs, Scan rhs) noexcept {
    return static_cast<Scan>(static_cast<uint32>(lhs) | static_cast<uint32>(rhs));
}

[[nodiscard]] constexpr bool operator&(Scan lhs, Scan rhs) noexcept {
    return (static_cast<uint32>(lhs) & static_cast<uint32>(rhs)) != 0;
}

// --- Function pointer conversion ---------------------------------------------------------------

template <class T>
    requires(sizeof(T) == sizeof(FuncPtr) && std::is_trivially_copyable_v<T>)
constexpr FuncPtr toFuncPtr(T value) noexcept {
    return std::bit_cast<FuncPtr>(value);
}

// Itanium C++ ABI pointer to member function: { function pointer or vtable offset, this-adjustment }.
template <class T>
    requires(std::is_member_function_pointer_v<T> && sizeof(T) == sizeof(FuncPtr) + sizeof(std::ptrdiff_t))
constexpr FuncPtr toFuncPtr(T value) noexcept {
    struct Parts {
        FuncPtr        fp;
        std::ptrdiff_t adjustment;
    };
    return std::bit_cast<Parts>(value).fp;
}

/// True when `value` points at a virtual member function. Such a pointer holds a vtable offset
/// instead of a code address, so it can not be used as a hook target.
template <class T>
    requires(std::is_member_function_pointer_v<T> && sizeof(T) == sizeof(FuncPtr) + sizeof(std::ptrdiff_t))
[[nodiscard]] constexpr bool isVirtualMember(T value) noexcept {
    struct Parts {
        FuncPtr        fp;
        std::ptrdiff_t adjustment;
    };
    auto const parts = std::bit_cast<Parts>(value);
#if defined(__arm__) || defined(__aarch64__)
    return (parts.adjustment & 1)
        != 0; // the ARM variant of the ABI (AArch32 and AArch64) keeps the flag in the adjustment
#else
    return (std::bit_cast<std::uintptr_t>(parts.fp) & 1) != 0;
#endif
}

/// Vtable slot of a virtual member function pointer, std::nullopt for a non-virtual one.
template <class T>
    requires(std::is_member_function_pointer_v<T> && sizeof(T) == sizeof(FuncPtr) + sizeof(std::ptrdiff_t))
[[nodiscard]] constexpr std::optional<std::size_t> virtualSlot(T value) noexcept {
    if (!isVirtualMember(value)) return std::nullopt;
    struct Parts {
        FuncPtr        fp;
        std::ptrdiff_t adjustment;
    };
    auto const offset = std::bit_cast<std::uintptr_t>(std::bit_cast<Parts>(value).fp);
#if defined(__arm__) || defined(__aarch64__)
    return offset / sizeof(void*);
#else
    return (offset - 1) / sizeof(void*);
#endif
}

// --- Raw object access -----------------------------------------------------------------------------

/// Reads/writes a `T` located `offset` bytes after `ptr`.
template <class T, class Pointer>
[[nodiscard]] constexpr T& dAccess(Pointer ptr, std::ptrdiff_t offset) noexcept {
    return *reinterpret_cast<T*>(reinterpret_cast<std::uintptr_t>(ptr) + static_cast<std::uintptr_t>(offset));
}

/// Calls virtual function number `Index` of `self`.
template <std::size_t Index, class Ret, class... Args>
Ret virtualCall(void* self, Args... args) {
    using Fn = Ret (*)(void*, Args...);
    return (*reinterpret_cast<Fn**>(self))[Index](self, args...);
}

template <class Ret, class... Args>
Ret virtualCallAt(std::size_t index, void* self, Args... args) {
    using Fn = Ret (*)(void*, Args...);
    return (*reinterpret_cast<Fn**>(self))[index](self, args...);
}

} // namespace minsa::memory

/// Declares a field at a fixed byte offset of a game class:  CLASS_FIELD(short, mId, 0x8A)
/// Uses the clang `__declspec(property)` extension (-fdeclspec).
#define CLASS_FIELD(type, name, offset)                                                                                \
    __declspec(property(get = minsaGetField_##name, put = minsaSetField_##name)) type name;                            \
    type& minsaGetField_##name() const { return ::minsa::memory::dAccess<type>(this, offset); }                        \
    template <class T>                                                                                                 \
    void minsaSetField_##name(const T& value) {                                                                        \
        ::minsa::memory::dAccess<type>(this, offset) = value;                                                          \
    }
