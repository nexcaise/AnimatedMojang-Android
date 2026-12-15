#pragma once

#include <filesystem>

#include "minsa/api/io/LogMessage.h"

namespace minsa::io {

/// Destination of log records. Implementations must be thread-safe: a sink can be shared by several
/// loggers and is called from whichever thread logs.
class Sink {
public:
    virtual ~Sink() = default;

    virtual void write(LogMessage const& message) = 0;
    virtual void flush() {}
};

/// logcat on Android, stderr everywhere else.
class MINSA_API ConsoleSink final : public Sink {
public:
    void write(LogMessage const& message) override;
    void flush() override;
};

/// Appends "[time] [LEVEL] [logger] text" lines to a file.
class MINSA_API FileSink final : public Sink {
public:
    explicit FileSink(std::filesystem::path const& path);
    ~FileSink() override;

    FileSink(FileSink const&)            = delete;
    FileSink& operator=(FileSink const&) = delete;

    /// False when the file could not be opened; writes are then dropped.
    [[nodiscard]] bool isOpen() const noexcept;

    void write(LogMessage const& message) override;
    void flush() override;

private:
    struct Impl;
    std::unique_ptr<Impl> mImpl;
};

} // namespace minsa::io
