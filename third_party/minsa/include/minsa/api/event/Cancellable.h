#pragma once

#include "minsa/api/Global.h"

namespace minsa::event {

/// Base class of events that listeners may cancel. Once an event is cancelled, later listeners are
/// skipped unless they subscribed with `receiveCancelled`.
class Cancellable {
public:
    void cancel(bool value = true) noexcept { mCancelled = value; }

    [[nodiscard]] bool isCancelled() const noexcept { return mCancelled; }

    /// Address of the flag, for the dispatcher to re-read between listeners.
    [[nodiscard]] bool const* cancelFlag() const noexcept { return &mCancelled; }

private:
    bool mCancelled = false;
};

} // namespace minsa::event
