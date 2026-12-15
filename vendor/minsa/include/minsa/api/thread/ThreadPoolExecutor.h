#pragma once

#include "minsa/api/data/CancellableCallback.h"

namespace minsa::thread {

/// Fixed-size pool of named worker threads running queued callbacks, optionally after a delay.
///
///   minsa::thread::ThreadPoolExecutor pool{"MyMod", 2};
///   pool.execute([] { ... });
///   auto timer = pool.executeAfter([] { ... }, std::chrono::seconds(5));
///   timer->cancel();
class MINSA_API ThreadPoolExecutor {
public:
    using Duration = std::chrono::steady_clock::duration;

    explicit ThreadPoolExecutor(std::string name, size_t threads = 1);
    ~ThreadPoolExecutor();

    ThreadPoolExecutor(ThreadPoolExecutor const&)            = delete;
    ThreadPoolExecutor& operator=(ThreadPoolExecutor const&) = delete;

    /// Changes the number of workers. Queued callbacks are kept.
    void resize(size_t threads);

    [[nodiscard]] size_t size() const;

    /// Stops the workers (waiting for callbacks that are running) and drops everything still queued.
    /// Must not be called from a worker thread.
    void destroy();

    void execute(std::function<void()> callback) const;

    /// Runs `callback` after `delay`. The returned handle cancels it while it is still pending.
    std::shared_ptr<data::CancellableCallback> executeAfter(std::function<void()> callback, Duration delay) const;

private:
    struct Impl;
    std::unique_ptr<Impl> mImpl;
};

} // namespace minsa::thread
