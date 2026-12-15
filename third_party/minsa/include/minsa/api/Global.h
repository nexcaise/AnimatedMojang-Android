#pragma once

// Minimal set of headers and macros every Minsa header can rely on. Keep this file small:
// it is included by everything, so each addition costs compile time in every mod.

#if !defined(__linux__) && !defined(__ANDROID__)
#error "Minsa supports Android and Linux host development only."
#endif

#if defined(__ANDROID__) && !defined(__aarch64__)
#error "Minsa Android binaries support arm64-v8a only."
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "minsa/api/base/Macro.h"
#include "minsa/api/base/StdInt.h"
