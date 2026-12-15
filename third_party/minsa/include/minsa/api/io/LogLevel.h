#pragma once

#include "minsa/api/Global.h"

namespace minsa::io {

enum class LogLevel : int {
    Off   = -1,
    Fatal = 0,
    Error,
    Warn,
    Info,
    Debug,
    Trace,
};

[[nodiscard]] constexpr std::string_view toString(LogLevel level) noexcept {
    switch (level) {
    case LogLevel::Fatal:
        return "FATAL";
    case LogLevel::Error:
        return "ERROR";
    case LogLevel::Warn:
        return "WARN";
    case LogLevel::Info:
        return "INFO";
    case LogLevel::Debug:
        return "DEBUG";
    case LogLevel::Trace:
        return "TRACE";
    default:
        return "OFF";
    }
}

} // namespace minsa::io
