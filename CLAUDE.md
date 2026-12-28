# CLAUDE.md

Guidance for Claude Code when working in this repository.

## Project

livewall renders live wallpapers (GLSL shaders and looping video) behind the
Linux desktop. It is in early development: on X11 it renders a shader or a
looping video as the wallpaper and pauses behind fullscreen or maximized windows. See the roadmap in
[README.md](README.md) for milestone order; work on milestones in that order
unless told otherwise.

## Build and run

```sh
cmake -S . -B build && cmake --build build && ./build/livewall
./build/livewall --window -v shaders/plasma.frag   # test in a normal window, log pauses
```

Sanitizer build (use it when touching memory-sensitive code):

```sh
cmake -S . -B build-asan -DLIVEWALL_SANITIZE=ON && cmake --build build-asan
```

Tests: `ctest --test-dir build --output-on-failure`. Tests are plain executables
(no framework) under `tests/`, registered with `add_test` in CMakeLists.txt.
Logic that can be tested without a display belongs in `livewall_core`, the
platform-independent library the program and the tests both link.

The X11 code needs a real session to test. When checking window-manager
behaviour, use test windows you open yourself (for example `xclock`), never the
user's own windows.

## Code conventions

- C++20, no compiler extensions. Builds must stay clean under
  `-Wall -Wextra -Wpedantic`.
- Format with clang-format using the repo's `.clang-format` (LLVM base,
  4-space indent, 100-column limit).
- Prefer RAII wrappers for X11, GLX and (later) mpv handles; no raw
  owning pointers.
- Keep platform backends separate (X11 now, Wayland later) behind a small
  interface so rendering code does not depend on the windowing system.
- New dependencies go through `find_package`/`pkg-config` in CMakeLists.txt,
  and the apt install line in README.md must be updated to match.

## Architecture

Built:

- **X11 backend** ([src/x11_backend.cpp](src/x11_backend.cpp)): a
  `_NET_WM_WINDOW_TYPE_DESKTOP` window over the root window with an OpenGL 3.3
  core GLX context, vsync when available. Also reads EWMH hints
  (`_NET_CLIENT_LIST`, `_NET_WM_STATE`, `_NET_WORKAREA`, `_NET_FRAME_EXTENTS`)
  to report fullscreen and maximized windows. Installs an X error handler that
  ignores `BadWindow`, since other clients' windows can vanish mid-query.
- **Shader renderer** ([src/shader_renderer.cpp](src/shader_renderer.cpp)):
  wraps the user's `mainImage()` with `iResolution`, `iTime`, `iMouse` and draws
  one full-screen triangle. GL entry points come straight from libGL
  (`GL_GLEXT_PROTOTYPES`); there is no loader yet.
- **Video player** ([src/video_player.cpp](src/video_player.cpp)): libmpv's
  OpenGL render API with `hwdec=auto-safe`, muted, looping, cropped to fill. mpv
  decodes and keeps time on its own threads and signals new frames; `main.cpp`
  draws only when one is ready. The render thread must not make synchronous mpv
  calls after setup (use the `_async` ones). NVDEC frames stay on the GPU; mpv
  needs EGL for the same with VA-API, so under GLX that copies frames through RAM.
- **Media kind** ([src/media_kind.cpp](src/media_kind.cpp), in `livewall_core`):
  picks video or shader by file extension; unknown extensions are shaders.
- **Pause policy** ([src/pause_policy.cpp](src/pause_policy.cpp), in
  `livewall_core`): pauses when fullscreen/maximized windows cover at least 95%
  of the work area (the screen minus panels and docks). Coverage is an area
  union, so multiple monitors work without XRandR: one maximized window on one
  of two monitors does not pause. `main.cpp` checks every 250 ms and freezes
  `iTime`, or pauses mpv, while paused.
- **Frame pacer** ([src/frame_pacer.cpp](src/frame_pacer.cpp), in
  `livewall_core`): computes frame deadlines for `--fps` (default 30, 0 = no
  cap); `main.cpp` does the sleeping. Vsync stays on regardless.

Planned, in roadmap order:

- **Power policy, rest**: pause when the session is locked or on battery.
- **Config + CLI**: config file and `livewall set <file>`.
- **Wayland backend**: `wlr-layer-shell` background surface.
- **Settings GUI**: GTK4 + libadwaita (gtkmm-4). The UI mockup (Library,
  Performance and tray screens) is a Claude design canvas:
  https://claude.ai/artifact/BfRXLGxGJJtHJVwt6JvM4y

## Git

- Work on a branch, not `main`, for anything beyond trivial changes.
- Never commit or push without asking first.
- No AI attribution anywhere: no "Written by Claude", "Co-Authored-By"
  trailers naming an AI model, "Generated with Claude Code" or similar, in
  code, comments, commit messages or PR descriptions.
