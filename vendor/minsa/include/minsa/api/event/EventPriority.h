#pragma once

#include "minsa/api/Global.h"

namespace minsa::event {

/// Listener order: lower values run first, equal values keep subscription order.
enum class EventPriority : int {
    Highest = 0,
    High    = 100,
    Normal  = 200,
    Low     = 300,
    Lowest  = 400,
};

} // namespace minsa::event
