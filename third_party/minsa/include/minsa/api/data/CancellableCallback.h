#pragma once

#include "minsa/api/Global.h"

namespace minsa::data {

/// A callback that can be cancelled until it has started running. Thread-safe.
class CancellableCallback {
public:
    explicit CancellableCallback(std::function<void()> callback) : mCallback(std::move(callback)) {}

    /// Prevents the callback from running. Returns true when it had not run (or started) yet.
    bool cancel() noexcept {
        State expected = State::Pending;
        return mState.compare_exchange_strong(expected, State::Cancelled);
    }

    [[nodiscard]] bool isCancelled() const noexcept { return mState.load() == State::Cancelled; }
    [[nodiscard]] bool isDone() const noexcept { return mState.load() == State::Done; }

    /// Runs the callback unless it was cancelled or already ran. Returns true when it ran.
    bool run() {
        State expected = State::Pending;
        if (!mState.compare_exchange_strong(expected, State::Done)) return false;
        if (mCallback) mCallback();
        return true;
    }

private:
    enum class State : uint8 { Pending, Cancelled, Done };

    std::function<void()> mCallback;
    std::atomic<State>    mState{State::Pending};
};

} // namespace minsa::data
