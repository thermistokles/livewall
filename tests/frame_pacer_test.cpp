// Unit tests for the frame pacer. Run with `ctest --test-dir build`.

#include "frame_pacer.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>

using namespace livewall;
using namespace std::chrono_literals;

namespace {

int g_failures = 0;

void check(bool ok, const char *what) {
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++g_failures;
    }
}

const FramePacer::Clock::time_point kStart{1h};

// Frames drawn in ten simulated seconds when each wake-up is `late` past the
// deadline and each frame takes `cost` to draw.
int frames_in_ten_seconds(int fps, std::chrono::microseconds late,
                          std::chrono::microseconds cost) {
    FramePacer pacer(fps);
    auto now = kStart;
    int frames = 0;
    while (now < kStart + 10s) {
        pacer.frame_started(now);
        ++frames;
        now = std::max(now + cost, pacer.next_frame() + late);
    }
    return frames;
}

bool about(int value, int expected) { return value >= expected - 2 && value <= expected + 2; }

} // namespace

int main() {
    check(FramePacer(30).next_frame() <= kStart, "the first frame is due at once");

    check(about(frames_in_ten_seconds(30, 0us, 1000us), 300), "30 fps cap");
    check(about(frames_in_ten_seconds(60, 0us, 1000us), 600), "60 fps cap");
    check(about(frames_in_ten_seconds(30, 2000us, 1000us), 300),
          "late wake-ups do not lower the average rate");
    check(about(frames_in_ten_seconds(30, 0us, 50000us), 200),
          "frames slower than the cap run back to back");

    // No cap: the next frame is always due.
    FramePacer uncapped(0);
    uncapped.frame_started(kStart);
    check(uncapped.next_frame() <= kStart, "0 means no cap");

    // After a long pause there is no burst of catch-up frames.
    FramePacer pacer(30);
    pacer.frame_started(kStart);
    const auto resumed = kStart + 60s;
    int burst = 0;
    while (pacer.next_frame() <= resumed && burst < 100) {
        pacer.frame_started(resumed);
        ++burst;
    }
    check(burst <= 2, "no burst of frames after a pause");

    if (g_failures == 0) {
        std::printf("all frame pacer tests passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
