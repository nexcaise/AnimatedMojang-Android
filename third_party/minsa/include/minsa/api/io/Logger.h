#pragma once

#include <format>
#include <shared_mutex>

#include "minsa/api/io/LogLevel.h"
#include "minsa/api/io/Sink.h"

namespace minsa::io {

/// Named logger that fans records out to its sinks. A new logger starts at Info level with a
/// ConsoleSink attached.
///
///   minsa::io::Logger logger{"MyMod"};
///   logger.info("hooked {} functions", count);
class MINSA_API Logger {
public:
    explicit Logger(std::string name);
    ~Logger();

    Logger(Logger const&)            = delete;
    Logger& operator=(Logger const&) = delete;

    [[nodiscard]] std::string const& name() const noexcept { return mName; }

    void                   setLevel(LogLevel level) noexcept { mLevel.store(level, std::memory_order_relaxed); }
    [[nodiscard]] LogLevel level() const noexcept { return mLevel.load(std::memory_order_relaxed); }

    [[nodiscard]] bool shouldLog(LogLevel level) const noexcept {
        LogLevel const threshold = this->level();
        return threshold != LogLevel::Off && level != LogLevel::Off && level <= threshold;
    }

    void addSink(std::shared_ptr<Sink> sink);
    void clearSinks();

    /// Flushes every sink.
    void flush() const;

    /// Writes an already formatted message.
    void print(LogLevel level, std::string_view text) const;

    template <class... Args>
    void log(LogLevel level, std::format_string<Args...> format, Args&&... args) const {
        if (shouldLog(level)) print(level, std::format(format, std::forward<Args>(args)...));
    }

    template <class... Args>
    void fatal(std::format_string<Args...> format, Args&&... args) const {
        log(LogLevel::Fatal, format, std::forward<Args>(args)...);
    }
    template <class... Args>
    void error(std::format_string<Args...> format, Args&&... args) const {
        log(LogLevel::Error, format, std::forward<Args>(args)...);
    }
    template <class... Args>
    void warn(std::format_string<Args...> format, Args&&... args) const {
        log(LogLevel::Warn, format, std::forward<Args>(args)...);
    }
    template <class... Args>
    void info(std::format_string<Args...> format, Args&&... args) const {
        log(LogLevel::Info, format, std::forward<Args>(args)...);
    }
    template <class... Args>
    void debug(std::format_string<Args...> format, Args&&... args) const {
        log(LogLevel::Debug, format, std::forward<Args>(args)...);
    }
    template <class... Args>
    void trace(std::format_string<Args...> format, Args&&... args) const {
        log(LogLevel::Trace, format, std::forward<Args>(args)...);
    }

private:
    std::string                        mName;
    std::atomic<LogLevel>              mLevel{LogLevel::Info};
    mutable std::shared_mutex          mSinkMutex;
    std::vector<std::shared_ptr<Sink>> mSinks;
};

} // namespace minsa::io
