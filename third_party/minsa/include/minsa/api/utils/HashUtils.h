#pragma once

#include "minsa/api/Global.h"

namespace minsa::utils {

/// 64-bit FNV-1a. Stable across compilers and shared libraries, so it can identify types by name.
[[nodiscard]] constexpr uint64 fnv1a64(std::string_view text) noexcept {
    uint64 hash = 14695981039346656037ull;
    for (char const c : text) {
        hash ^= static_cast<uchar>(c);
        hash *= 1099511628211ull;
    }
    return hash;
}

/// Mixes `value` into `seed` (boost::hash_combine).
constexpr void hashCombine(size_t& seed, size_t value) noexcept {
    seed ^= value + 0x9e3779b97f4a7c15ull + (seed << 6) + (seed >> 2);
}

} // namespace minsa::utils
