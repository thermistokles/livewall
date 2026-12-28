#include "pause_policy.hpp"

#include <algorithm>
#include <utility>

namespace livewall {

namespace {

// Clips `r` to `bounds`. Returns false if nothing is left.
bool clip(const Rect &r, const Rect &bounds, Rect &out) {
    const int x0 = std::max(r.x, bounds.x);
    const int y0 = std::max(r.y, bounds.y);
    const int x1 = std::min(r.x + r.width, bounds.x + bounds.width);
    const int y1 = std::min(r.y + r.height, bounds.y + bounds.height);
    if (x1 <= x0 || y1 <= y0) {
        return false;
    }
    out = {x0, y0, x1 - x0, y1 - y0};
    return true;
}

} // namespace

double covered_fraction(const std::vector<Rect> &rects, const Rect &screen) {
    const long long screen_area = static_cast<long long>(screen.width) * screen.height;
    if (screen_area <= 0) {
        return 0.0;
    }

    std::vector<Rect> clipped;
    std::vector<int> xs;
    for (const Rect &r : rects) {
        Rect c;
        if (clip(r, screen, c)) {
            clipped.push_back(c);
            xs.push_back(c.x);
            xs.push_back(c.x + c.width);
        }
    }
    std::sort(xs.begin(), xs.end());
    xs.erase(std::unique(xs.begin(), xs.end()), xs.end());

    // Sweep vertical strips between consecutive x edges; in each strip, merge the
    // y intervals of the rectangles spanning it. Window counts are small, so the
    // quadratic cost does not matter.
    long long covered = 0;
    std::vector<std::pair<int, int>> spans;
    for (std::size_t i = 0; i + 1 < xs.size(); ++i) {
        const int left = xs[i];
        const int right = xs[i + 1];
        spans.clear();
        for (const Rect &c : clipped) {
            if (c.x <= left && c.x + c.width >= right) {
                spans.emplace_back(c.y, c.y + c.height);
            }
        }
        std::sort(spans.begin(), spans.end());
        long long height = 0;
        int run_start = 0;
        int run_end = 0;
        bool in_run = false;
        for (const auto &[top, bottom] : spans) {
            if (!in_run || top > run_end) {
                if (in_run) {
                    height += run_end - run_start;
                }
                run_start = top;
                run_end = bottom;
                in_run = true;
            } else {
                run_end = std::max(run_end, bottom);
            }
        }
        if (in_run) {
            height += run_end - run_start;
        }
        covered += height * (right - left);
    }
    return static_cast<double>(covered) / static_cast<double>(screen_area);
}

PauseReason pause_reason(const std::vector<CoveringWindow> &windows, const Rect &area,
                         const PauseOptions &options) {
    std::vector<Rect> fullscreen;
    std::vector<Rect> both;
    for (const CoveringWindow &w : windows) {
        if (w.state == WindowState::Fullscreen && options.on_fullscreen) {
            fullscreen.push_back(w.rect);
            both.push_back(w.rect);
        } else if (w.state == WindowState::Maximized && options.on_maximized) {
            both.push_back(w.rect);
        }
    }
    if (!fullscreen.empty() && covered_fraction(fullscreen, area) >= options.coverage_threshold) {
        return PauseReason::Fullscreen;
    }
    // A fullscreen window on one monitor and a maximized one on the other also hide it all.
    if (both.size() > fullscreen.size() &&
        covered_fraction(both, area) >= options.coverage_threshold) {
        return PauseReason::Maximized;
    }
    return PauseReason::None;
}

const char *to_string(PauseReason reason) {
    switch (reason) {
    case PauseReason::Fullscreen:
        return "fullscreen window";
    case PauseReason::Maximized:
        return "maximized window";
    case PauseReason::None:
        break;
    }
    return "none";
}

} // namespace livewall
