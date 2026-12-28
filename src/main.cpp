// livewall: live wallpapers for Linux.
//
// On X11, opens a desktop-type window behind all others and renders a GLSL
// shader or a looping video into it, pausing while fullscreen or maximized windows hide it.

#include "frame_pacer.hpp"
#include "media_kind.hpp"
#include "pause_policy.hpp"
#include "shader_renderer.hpp"
#include "video_player.hpp"
#include "x11_backend.hpp"

#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <exception>
#include <fstream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>

#ifndef LIVEWALL_VERSION
#define LIVEWALL_VERSION "dev"
#endif

namespace {

using Clock = std::chrono::steady_clock;

// How often to ask the window manager whether the wallpaper is hidden. Also the
// longest delay before rendering resumes once it is visible again.
constexpr auto kPauseCheckInterval = std::chrono::milliseconds(250);

// Slow ambient motion looks fine at 30, at half the work of a 60 Hz display or less.
constexpr int kDefaultFps = 30;
constexpr int kMaxFps = 1000;

std::atomic<bool> g_quit{false};

void on_signal(int) { g_quit = true; }

void print_usage(const char *argv0) {
    std::printf("Usage: %s [options] [file]\n"
                "\n"
                "Shows a Shadertoy-style GLSL shader or a looping, muted video as the\n"
                "desktop wallpaper. Files with a video extension (.mp4, .webm, .mkv, ...)\n"
                "play as video; anything else is read as a shader. With no file, a\n"
                "built-in shader is used.\n"
                "\n"
                "  --window                 open an ordinary window instead (for testing)\n"
                "  --fps N                  draw at most N frames per second (default %d);\n"
                "                           0 removes the cap and follows the display\n"
                "  --no-pause-fullscreen    keep rendering behind fullscreen windows\n"
                "  --no-pause-maximized     keep rendering behind maximized windows\n"
                "  -v, --verbose            report pauses, resumes and the video decoder\n"
                "  --version                print the version and exit\n"
                "  -h, --help               show this help\n",
                argv0, kDefaultFps);
}

// Parses a whole number from 0 to kMaxFps; returns false for anything else.
bool parse_fps(const char *text, int &fps) {
    const char *end = text + std::strlen(text);
    int value = 0;
    const auto [stop, error] = std::from_chars(text, end, value);
    if (error != std::errc{} || stop != end || value < 0 || value > kMaxFps) {
        return false;
    }
    fps = value;
    return true;
}

std::string read_file(const char *path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error(std::string("cannot open ") + path);
    }
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

// Seconds of shader time: wall time minus the time spent paused, so animations
// continue where they stopped instead of jumping ahead.
class ShaderClock {
  public:
    void set_paused(bool paused, Clock::time_point now) {
        if (paused && !paused_) {
            paused_at_ = now;
        } else if (!paused && paused_) {
            paused_total_ += now - paused_at_;
        }
        paused_ = paused;
    }

    float seconds(Clock::time_point now) const {
        return std::chrono::duration<float>(now - start_ - paused_total_).count();
    }

  private:
    Clock::time_point start_ = Clock::now();
    Clock::time_point paused_at_{};
    Clock::duration paused_total_{};
    bool paused_ = false;
};

} // namespace

int main(int argc, char **argv) {
    livewall::BackendOptions backend_options;
    livewall::PauseOptions pause_options;
    int fps = kDefaultFps;
    bool verbose = false;
    const char *path = nullptr;

    for (int i = 1; i < argc; ++i) {
        const char *arg = argv[i];
        if (std::strcmp(arg, "--window") == 0) {
            backend_options.windowed = true;
        } else if (std::strcmp(arg, "--fps") == 0) {
            if (i + 1 >= argc || !parse_fps(argv[++i], fps)) {
                std::fprintf(stderr, "livewall: --fps needs a whole number from 0 to %d\n",
                             kMaxFps);
                return 2;
            }
        } else if (std::strcmp(arg, "--no-pause-fullscreen") == 0) {
            pause_options.on_fullscreen = false;
        } else if (std::strcmp(arg, "--no-pause-maximized") == 0) {
            pause_options.on_maximized = false;
        } else if (std::strcmp(arg, "-v") == 0 || std::strcmp(arg, "--verbose") == 0) {
            verbose = true;
        } else if (std::strcmp(arg, "--version") == 0) {
            std::printf("livewall %s\n", LIVEWALL_VERSION);
            return 0;
        } else if (std::strcmp(arg, "--help") == 0 || std::strcmp(arg, "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        } else if (arg[0] == '-') {
            std::fprintf(stderr, "livewall: unknown option %s\n", arg);
            print_usage(argv[0]);
            return 2;
        } else if (path == nullptr) {
            path = arg;
        } else {
            std::fprintf(stderr, "livewall: only one file can be given\n");
            return 2;
        }
    }

    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);

    try {
        const bool is_video =
            path != nullptr && livewall::media_kind(path) == livewall::MediaKind::Video;
        std::string shader_source;
        if (!is_video) {
            shader_source =
                path != nullptr ? read_file(path) : livewall::ShaderRenderer::default_shader();
        }

        livewall::X11Backend backend(backend_options);
        // Exactly one of these is used. Both need the backend's OpenGL context.
        std::optional<livewall::ShaderRenderer> shader;
        std::optional<livewall::VideoPlayer> video;
        if (is_video) {
            livewall::VideoOptions video_options;
            video_options.gl_proc_address = livewall::X11Backend::gl_proc_address;
            video_options.verbose = verbose;
            video.emplace(path, video_options);
        } else {
            shader.emplace(shader_source);
        }

        livewall::FramePacer pacer(fps);
        ShaderClock shader_clock;
        livewall::PauseReason pause = livewall::PauseReason::None;
        Clock::time_point next_check = Clock::now();
        livewall::Size drawn_size;

        while (!g_quit && backend.process_events()) {
            if (video) {
                video->process_events();
            }

            const Clock::time_point now = Clock::now();
            if (now >= next_check) {
                next_check = now + kPauseCheckInterval;
                const livewall::PauseReason reason = livewall::pause_reason(
                    backend.covering_windows(), backend.work_area(), pause_options);
                if (reason != pause) {
                    if (verbose) {
                        if (reason == livewall::PauseReason::None) {
                            std::fprintf(stderr, "livewall: resumed\n");
                        } else {
                            std::fprintf(stderr, "livewall: paused (%s)\n",
                                         livewall::to_string(reason));
                        }
                    }
                    pause = reason;
                    const bool paused = pause != livewall::PauseReason::None;
                    shader_clock.set_paused(paused, now);
                    if (video) {
                        video->set_paused(paused);
                    }
                }
            }

            if (pause != livewall::PauseReason::None) {
                // Nothing to draw: the last frame stays on screen. Sleep until the next check.
                std::this_thread::sleep_until(next_check);
                continue;
            }

            if (pacer.next_frame() > now) {
                // Too early for another frame. Wake for the pause check if that comes first.
                std::this_thread::sleep_until(std::min(pacer.next_frame(), next_check));
                continue;
            }

            // A video only needs drawing for a new frame, or when the window was resized.
            const livewall::Size size = backend.size();
            const bool resized = size.width != drawn_size.width || size.height != drawn_size.height;
            if (video && !video->frame_ready() && !resized) {
                video->wait_for_frame(next_check);
                continue;
            }
            pacer.frame_started(now);
            drawn_size = size;

            if (video) {
                video->render(size.width, size.height);
            } else {
                float mouse_x = 0.0f;
                float mouse_y = 0.0f;
                backend.pointer(mouse_x, mouse_y);
                shader->render(size.width, size.height, shader_clock.seconds(now), mouse_x,
                               mouse_y);
            }
            backend.swap_buffers(); // Blocks on vblank when swap control is available.
        }
    } catch (const std::exception &e) {
        std::fprintf(stderr, "livewall: %s\n", e.what());
        return 1;
    }
    return 0;
}
