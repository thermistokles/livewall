# livewall

Live wallpapers for Linux: GLSL shaders and video rendered behind your desktop.

## Status

Early development. On X11, shaders and looping videos render as the wallpaper and
pause behind fullscreen or maximized windows.

## Roadmap

1. **X11 backend.** Create a window that the window manager treats as the
   desktop (`_NET_WM_WINDOW_TYPE_DESKTOP`) and render a GLSL shader into it
   with OpenGL.
2. **Pause when hidden.** Stop rendering when a fullscreen or maximized window
   covers the screen, when the screen is locked, or when running on battery.
   Add a frame-rate cap.
3. **Video.** Play looping video through libmpv with hardware decoding
   (VA-API/NVDEC).
4. **Configuration.** A config file and a small CLI (`livewall set <file>`).
5. **Wayland.** Support wlroots compositors and KDE through `wlr-layer-shell`.
6. **Later.** Multiple monitors, a settings GUI, GNOME Wayland through a
   Shell extension.

## Dependencies (Ubuntu/Debian)

```sh
sudo apt install build-essential cmake pkg-config libx11-dev libgl-dev libmpv-dev
```

## Building

```sh
cmake -S . -B build
cmake --build build
./build/livewall                        # built-in shader as the wallpaper
./build/livewall shaders/plasma.frag    # your own shader
./build/livewall ~/Videos/waves.mp4     # a looping video
./build/livewall --window shaders/plasma.frag  # in a normal window, for testing
ctest --test-dir build                  # run the tests
```

Rendering pauses while fullscreen or maximized windows hide the wallpaper.
Turn that off with `--no-pause-fullscreen` or `--no-pause-maximized`; add `-v`
to see when it pauses and resumes. `livewall --help` lists all options.

Rendering is capped at 30 frames per second to keep GPU use low. Change that
with `--fps N`; `--fps 0` removes the cap and follows the display's refresh rate.
Animations run at the same speed either way.

Files with a video extension (`.mp4`, `.webm`, `.mkv` and so on) play as video;
anything else is read as a shader. Videos loop without sound and fill the screen,
cropping whatever does not fit. The frame cap applies to them too, so use
`--fps 60` or `--fps 0` to see every frame of a 60 fps video. Hardware decoding is
used when available; `-v` shows which decoder was chosen.

Shaders use the Shadertoy convention: define
`void mainImage(out vec4 fragColor, in vec2 fragCoord)` and use the uniforms
`iResolution`, `iTime` and `iMouse`.

For a debug build that catches memory errors:

```sh
cmake -S . -B build-asan -DLIVEWALL_SANITIZE=ON
cmake --build build-asan
```
