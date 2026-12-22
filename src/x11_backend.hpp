// X11 backend: a desktop-type window with a GLX OpenGL context.
#pragma once

#include <memory>

namespace livewall {

struct Size {
    int width = 0;
    int height = 0;
};

struct BackendOptions {
    // Open an ordinary window instead of a desktop window. Useful for development.
    bool windowed = false;
    Size windowed_size{1280, 720};
};

// Owns the X connection, the window and the GL context. Rendering code only sees
// this interface, so a Wayland backend can provide the same calls later.
class X11Backend {
  public:
    explicit X11Backend(const BackendOptions &options);
    ~X11Backend();

    X11Backend(const X11Backend &) = delete;
    X11Backend &operator=(const X11Backend &) = delete;

    // Handles pending window-system events. Returns false once the window was closed.
    bool process_events();

    Size size() const;

    // Pointer position in window pixels, origin at the bottom left (Shadertoy convention).
    void pointer(float &x, float &y) const;

    void swap_buffers();

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace livewall
