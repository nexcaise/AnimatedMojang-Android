#pragma once

// Compiler and export macros shared by every Minsa header.

#if !defined(__clang__)
#error "Minsa must be built with Clang (the Android NDK toolchain, or clang on Linux)."
#endif

#define MINSA_VA_EXPAND(...)    __VA_ARGS__
#define MINSA_STRINGIFY_IMPL(x) #x
#define MINSA_STRINGIFY(x)      MINSA_STRINGIFY_IMPL(x)
#define MINSA_CONCAT_IMPL(a, b) a##b
#define MINSA_CONCAT(a, b)      MINSA_CONCAT_IMPL(a, b)

#define MINSA_EXPORT        __attribute__((visibility("default")))
#define MINSA_HIDDEN        __attribute__((visibility("hidden")))
#define MINSA_NOINLINE      __attribute__((noinline))
#define MINSA_ALWAYS_INLINE inline __attribute__((always_inline))
#define MINSA_USED          __attribute__((used))

// Exported entry point of libminsa.so. Everything else is hidden by -fvisibility=hidden.
#ifndef MINSA_API
#define MINSA_API [[maybe_unused]] MINSA_EXPORT
#endif

#ifndef MINSA_NDAPI
#define MINSA_NDAPI [[nodiscard]] MINSA_API
#endif

// Unique type per expansion, used to give every macro-generated hook its own identity.
#ifndef MINSA_UNIQUE_TYPE
#define MINSA_UNIQUE_TYPE decltype(([] {}))
#endif
