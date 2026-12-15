#pragma once

#include "minsa/api/memory/Memory.h"

namespace minsa::memory {

/// Overwrites `size` bytes at `address`. `backup`, when given, receives the previous bytes. The write
/// is tracked, so it is undone by revertPatch() or when Minsa unloads.
///
/// Minsa does not suspend other threads: make sure nothing executes the target bytes meanwhile.
MINSA_API bool writeBytes(Address address, void const* bytes, std::size_t size, void* backup = nullptr);

/// Replaces `size` bytes of code with no-op instructions of the current architecture.
MINSA_API bool nop(Address address, std::size_t size);

/// Restores the bytes that were at `address` before the most recent tracked write there.
MINSA_API bool revertPatch(Address address);

template <class T>
[[nodiscard]] bool writeValue(Address address, T const& value, T* backup = nullptr) {
    static_assert(std::is_trivially_copyable_v<T>);
    return writeBytes(address, &value, sizeof(T), backup);
}

} // namespace minsa::memory
