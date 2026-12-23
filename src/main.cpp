// livewall: live wallpapers for Linux.
//
// On X11, opens a desktop-type window behind all others and renders a GLSL
// shader into it, pausing while fullscreen or maximized windows hide it.

#include "pause_policy.hpp"
#include "shader_renderer.hpp"
#include "x11_backend.hpp"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <exception>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>

#ifndef LIVEWALL_VERSION
#define LIVEWALL_VERSION "dev"
#endif

namespace {

using Clock = std::chrono::steady_clock;

// How often to ask the window manager whether the wallpaper is hidden. Also the
// longest delay before rendering resumes once it is visible again.
constexpr auto kPauseCheckInterval = std::chrono::milliseconds(250);

std::atomic<bool> g_quit{false};

void on_signal(int) { g_quit = true; }

void print_usage(const char *argv0) {
    std::printf("Usage: %s [options] [shader.frag]\n"
                "\n"
                "Renders a Shadertoy-style GLSL shader as the desktop wallpaper.\n"
                "With no shader file, a built-in one is used.\n"
                "\n"
                "  --window                 open an ordinary window instead (for testing)\n"
                "  --no-pause-fullscreen    keep rendering behind fullscreen windows\n"
                "  --no-pause-maximized     keep rendering behind maximized windows\n"
                "  -v, --verbose            report when rendering pauses and resumes\n"
                "  --version                print the version and exit\n"
                "  -h, --help               show this help\n",
                argv0);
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
    bool verbose = false;
    const char *shader_path = nullptr;

    for (int i = 1; i < argc; ++i) {
        const char *arg = argv[i];
        if (std::strcmp(arg, "--window") == 0) {
            backend_options.windowed = true;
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
        } else if (shader_path == nullptr) {
            shader_path = arg;
        } else {
            std::fprintf(stderr, "livewall: only one shader file can be given\n");
            return 2;
        }
    }

    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);

    try {
        const std::string source = shader_path != nullptr
                                       ? read_file(shader_path)
                                       : std::string(livewall::ShaderRenderer::default_shader());

        livewall::X11Backend backend(backend_options);
        livewall::ShaderRenderer renderer(source);

        ShaderClock shader_clock;
        livewall::PauseReason pause = livewall::PauseReason::None;
        Clock::time_point next_check = Clock::now();

        while (!g_quit && backend.process_events()) {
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
                    shader_clock.set_paused(pause != livewall::PauseReason::None, now);
                }
            }

            if (pause != livewall::PauseReason::None) {
                // Nothing to draw: the last frame stays on screen. Sleep until the next check.
                std::this_thread::sleep_until(next_check);
                continue;
            }

            const livewall::Size size = backend.size();
            float mouse_x = 0.0f;
            float mouse_y = 0.0f;
            backend.pointer(mouse_x, mouse_y);

            renderer.render(size.width, size.height, shader_clock.seconds(now), mouse_x, mouse_y);
            backend.swap_buffers(); // Blocks on vblank when swap control is available.
        }
    } catch (const std::exception &e) {
        std::fprintf(stderr, "livewall: %s\n", e.what());
        return 1;
    }
    return 0;
}
