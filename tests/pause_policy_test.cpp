// Unit tests for the pause policy. Run with `ctest --test-dir build`.

#include "pause_policy.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

using namespace livewall;

namespace {

int g_failures = 0;

void check(bool ok, const char *what) {
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++g_failures;
    }
}

bool near(double a, double b) { return std::fabs(a - b) < 1e-9; }

const Rect kScreen{0, 0, 3840, 2160};
// Two side-by-side 1920x1080 monitors.
const Rect kDual{0, 0, 3840, 1080};
const Rect kLeft{0, 0, 1920, 1080};
const Rect kRight{1920, 0, 1920, 1080};

} // namespace

int main() {
    // covered_fraction
    check(near(covered_fraction({}, kScreen), 0.0), "no windows cover nothing");
    check(near(covered_fraction({kScreen}, kScreen), 1.0), "full-screen rect covers all");
    check(near(covered_fraction({{-100, -100, 5000, 5000}}, kScreen), 1.0),
          "rects are clipped to the screen");
    check(near(covered_fraction({{0, 0, 1920, 2160}, {0, 0, 1920, 2160}}, kScreen), 0.5),
          "overlapping rects are not counted twice");
    check(near(covered_fraction({{0, 0, 1920, 2160}, {1920, 0, 1920, 2160}}, kScreen), 1.0),
          "adjacent rects add up");
    check(near(covered_fraction({{0, 0, 2000, 2160}, {1000, 0, 2840, 1080}}, kScreen),
               (2000.0 * 2160 + 1840.0 * 1080) / (3840.0 * 2160)),
          "partly overlapping rects");
    check(near(covered_fraction({{5000, 0, 100, 100}}, kScreen), 0.0), "offscreen rect");
    check(near(covered_fraction({kScreen}, {0, 0, 0, 0}), 0.0), "empty screen");

    PauseOptions options;

    // Single monitor
    check(pause_reason({}, kScreen, options) == PauseReason::None, "nothing open: render");
    check(pause_reason({{kScreen, WindowState::Fullscreen}}, kScreen, options) ==
              PauseReason::Fullscreen,
          "fullscreen window pauses");
    // Ubuntu's top bar and dock stay visible next to a maximized window; the backend
    // passes the work area, which excludes them.
    const Rect work_area{132, 64, 3708, 2096};
    check(pause_reason({{work_area, WindowState::Maximized}}, work_area, options) ==
              PauseReason::Maximized,
          "maximized window filling the work area pauses");
    check(pause_reason({{{132, 64, 3000, 2096}, WindowState::Maximized}}, work_area, options) ==
              PauseReason::None,
          "window covering 81% of the work area does not pause");
    check(pause_reason({{{0, 0, 1920, 2160}, WindowState::Maximized}}, kScreen, options) ==
              PauseReason::None,
          "half-covering window does not pause");

    // Options
    PauseOptions no_fullscreen;
    no_fullscreen.on_fullscreen = false;
    check(pause_reason({{kScreen, WindowState::Fullscreen}}, kScreen, no_fullscreen) ==
              PauseReason::None,
          "--no-pause-fullscreen keeps rendering");
    PauseOptions no_maximized;
    no_maximized.on_maximized = false;
    check(pause_reason({{kScreen, WindowState::Maximized}}, kScreen, no_maximized) ==
              PauseReason::None,
          "--no-pause-maximized keeps rendering");
    check(pause_reason({{kScreen, WindowState::Fullscreen}}, kScreen, no_maximized) ==
              PauseReason::Fullscreen,
          "--no-pause-maximized still pauses for fullscreen");

    // Two monitors
    check(pause_reason({{kLeft, WindowState::Fullscreen}}, kDual, options) == PauseReason::None,
          "fullscreen on one of two monitors keeps rendering");
    check(pause_reason({{kLeft, WindowState::Fullscreen}, {kRight, WindowState::Fullscreen}},
                       kDual, options) == PauseReason::Fullscreen,
          "fullscreen on both monitors pauses");
    check(pause_reason({{kLeft, WindowState::Fullscreen}, {kRight, WindowState::Maximized}}, kDual,
                       options) == PauseReason::Maximized,
          "fullscreen plus maximized covering both monitors pauses");

    if (g_failures == 0) {
        std::printf("all pause policy tests passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
