// Small geometry types shared by backends and the pause policy.
#pragma once

namespace livewall {

struct Size {
    int width = 0;
    int height = 0;
};

// A rectangle in screen pixels, origin at the top left.
struct Rect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

} // namespace livewall
