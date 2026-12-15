#pragma once

#include <semaphore>

#include "minsa/api/Global.h"

namespace minsa::thread {

/// A sleep that another thread can cut short with interrupt().
class InterruptableSleep {
public:
    InterruptableSleep()                                     = default;
    InterruptableSleep(InterruptableSleep const&)            = delete;
    InterruptableSleep& operator=(InterruptableSleep const&) = delete;

    template <class Rep, class Period>
    void sleepFor(std::chrono::duration<Rep, Period> duration) {
        (void)mSemaphore.try_acquire_for(duration);
    }

    template <class Clock, class Duration>
    void sleepUntil(std::chrono::time_point<Clock, Duration> time) {
        (void)mSemaphore.try_acquire_until(time);
    }

    /// Sleeps until interrupt() is called.
    void sleep() { mSemaphore.acquire(); }

    void interrupt() { mSemaphore.release(); }

private:
    std::binary_semaphore mSemaphore{0};
};

} // namespace minsa::thread
