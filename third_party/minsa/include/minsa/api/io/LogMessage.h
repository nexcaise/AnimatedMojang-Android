#pragma once

#include "minsa/api/io/LogLevel.h"

namespace minsa::io {

/// One formatted log record as it is handed to every Sink.
struct LogMessage {
    LogLevel                              level;
    std::string_view                      logger;
    std::string_view                      text;
    std::chrono::system_clock::time_point time;
};

} // namespace minsa::io
