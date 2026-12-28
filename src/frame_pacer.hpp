// Limits how often frames are drawn. Works out deadlines only; the caller does
// the sleeping, so it can be tested without real time passing.
#pragma once

#include <chrono>

namespace livewall {

class FramePacer {
  public:
    using Clock = std::chrono::steady_clock;

    // `fps` of 0 means no cap: a frame is always due.
    explicit FramePacer(int fps);

    // When the next frame is due. In the past or equal to now means draw at once.
    Clock::time_point next_frame() const { return next_; }

    // Call when starting to draw a frame.
    void frame_started(Clock::time_point now);

  private:
    Clock::duration interval_{};
    Clock::time_point next_{};
};

} // namespace livewall
