// X11 backend: a desktop-type window with a GLX OpenGL context.
#pragma once

#include "geometry.hpp"
#include "pause_policy.hpp"

#include <memory>
#include <vector>

namespace livewall {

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

    // Looks up an OpenGL function by name, for libraries that load their own.
    static void *gl_proc_address(const char *name);

    // The area the wallpaper covers, in root-window coordinates.
    Rect screen_rect() const;

    // The screen minus panels and docks (EWMH _NET_WORKAREA), clipped to screen_rect().
    // Maximized windows fill this area. Falls back to screen_rect().
    Rect work_area() const;

    // Visible fullscreen and maximized windows on the current desktop, read from the
    // window manager's EWMH hints, including their title bars and borders. Empty if
    // the window manager does not provide the hints.
    std::vector<CoveringWindow> covering_windows() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace livewall
