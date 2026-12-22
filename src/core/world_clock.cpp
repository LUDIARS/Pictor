#include "pictor/core/world_clock.h"

#include <algorithm>
#include <cmath>

namespace pictor {

void WorldClock::set_time_scale(float scale) {
    if (!std::isfinite(scale) || scale <= 0.0f) return;
    time_scale_ = std::min(scale, kMaxTimeScale);
}

FrameTime WorldClock::advance(float real_delta) {
    FrameTime t;
    t.real_delta  = real_delta;
    t.time_scale  = time_scale_;
    t.paused      = paused_;
    t.world_delta = paused_ ? 0.0f : real_delta * time_scale_;

    real_time_  += static_cast<double>(t.real_delta);
    world_time_ += static_cast<double>(t.world_delta);
    return t;
}

} // namespace pictor
