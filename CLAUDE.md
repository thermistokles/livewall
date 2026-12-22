# CLAUDE.md

Guidance for Claude Code when working in this repository.

## Project

livewall renders live wallpapers (GLSL shaders, later looping video) behind the
Linux desktop. It is in early development: `src/main.cpp` only prints the
version. See the roadmap in [README.md](README.md) for milestone order; work on
milestones in that order unless told otherwise.

## Build and run

```sh
cmake -S . -B build && cmake --build build && ./build/livewall
```

Sanitizer build (use it when touching memory-sensitive code):

```sh
cmake -S . -B build-asan -DLIVEWALL_SANITIZE=ON && cmake --build build-asan
```

There is no test suite yet. When adding one, wire it into CMake with `ctest`.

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

## Architecture (planned)

- **Backend**: creates a `_NET_WM_WINDOW_TYPE_DESKTOP` window (X11) or a
  `wlr-layer-shell` background surface (Wayland).
- **Renderer**: OpenGL; shader wallpapers get Shadertoy-style uniforms
  (`iTime`, `iResolution`, `iMouse`).
- **Power policy**: pause when a fullscreen/maximized window covers the screen,
  the session is locked, or on battery; frame-rate cap.
- **Video**: libmpv with hardware decoding.
- **Config + CLI**: config file and `livewall set <file>`.
- **Settings GUI**: later; UI mockups are being designed before implementation.

## Git

- Work on a branch, not `main`, for anything beyond trivial changes.
- Never commit or push without asking first.
- No AI attribution anywhere: no "Written by Claude", "Co-Authored-By"
  trailers naming an AI model, "Generated with Claude Code" or similar, in
  code, comments, commit messages or PR descriptions.
