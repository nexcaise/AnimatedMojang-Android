#pragma once

#include "minsa/api/Global.h"

namespace minsa::thread {

/// Name of the calling thread as shown by debuggers, `top -H` and logcat.
MINSA_NDAPI std::optional<std::string> getThreadName();

/// Names the calling thread. The kernel keeps at most 15 characters; longer names are truncated.
MINSA_API bool setThreadName(std::string_view name);

} // namespace minsa::thread
