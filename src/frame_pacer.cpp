#include "frame_pacer.hpp"

#include <algorithm>

namespace livewall {

FramePacer::FramePacer(int fps) {
    if (fps > 0) {
        interval_ = std::chrono::duration_cast<Clock::duration>(std::chrono::seconds(1)) / fps;
    }
}

void FramePacer::frame_started(Clock::time_point now) {
    // Step from the previous deadline rather than from now, so that waking up a
    // little late does not lower the average rate. After a long gap (a pause or a
    // slow frame) start again from now instead of rushing to catch up.
    next_ = std::max(next_ + interval_, now);
}

} // namespace livewall
