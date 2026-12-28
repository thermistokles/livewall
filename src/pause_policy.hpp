// Decides when the wallpaper can stop rendering because nobody can see it.
// Independent of the windowing system: backends report windows, this decides.
#pragma once

#include "geometry.hpp"

#include <vector>

namespace livewall {

enum class WindowState { Fullscreen, Maximized };

// A visible window on the current desktop that may hide the wallpaper.
struct CoveringWindow {
    Rect rect;
    WindowState state = WindowState::Maximized;
};

struct PauseOptions {
    bool on_fullscreen = true;
    bool on_maximized = true;
    // Share of the area that must be hidden. Measured against the work area (the
    // screen minus panels and docks), so a maximized window covers about all of it.
    // Below 1.0 to allow for rounding and gaps; high enough that one maximized
    // window on one of two monitors does not count.
    double coverage_threshold = 0.95;
};

enum class PauseReason { None, Fullscreen, Maximized };

// Fraction (0..1) of `screen` covered by the union of `rects`.
double covered_fraction(const std::vector<Rect> &rects, const Rect &screen);

// `area` is where the wallpaper can be seen: normally the work area, so that
// panels and docks that stay on top of everything do not count.
PauseReason pause_reason(const std::vector<CoveringWindow> &windows, const Rect &area,
                         const PauseOptions &options);

const char *to_string(PauseReason reason);

} // namespace livewall
