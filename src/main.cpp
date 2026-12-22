// livewall: live wallpapers for Linux.
//
// Milestone 1: on X11, open a desktop-type window behind all others and
// render a GLSL shader into it.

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

#ifndef LIVEWALL_VERSION
#define LIVEWALL_VERSION "dev"
#endif

namespace {

std::atomic<bool> g_quit{false};

void on_signal(int) { g_quit = true; }

void print_usage(const char *argv0) {
    std::printf("Usage: %s [--window] [shader.frag]\n"
                "\n"
                "Renders a Shadertoy-style GLSL shader as the desktop wallpaper.\n"
                "With no shader file, a built-in one is used.\n"
                "\n"
                "  --window    open an ordinary window instead (for testing shaders)\n"
                "  --version   print the version and exit\n"
                "  --help      show this help\n",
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

} // namespace

int main(int argc, char **argv) {
    livewall::BackendOptions options;
    const char *shader_path = nullptr;

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--window") == 0) {
            options.windowed = true;
        } else if (std::strcmp(argv[i], "--version") == 0) {
            std::printf("livewall %s\n", LIVEWALL_VERSION);
            return 0;
        } else if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        } else if (argv[i][0] == '-') {
            std::fprintf(stderr, "livewall: unknown option %s\n", argv[i]);
            print_usage(argv[0]);
            return 2;
        } else if (shader_path == nullptr) {
            shader_path = argv[i];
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

        livewall::X11Backend backend(options);
        livewall::ShaderRenderer renderer(source);

        const auto start = std::chrono::steady_clock::now();
        while (!g_quit && backend.process_events()) {
            const livewall::Size size = backend.size();
            const float time =
                std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
            float mouse_x = 0.0f;
            float mouse_y = 0.0f;
            backend.pointer(mouse_x, mouse_y);

            renderer.render(size.width, size.height, time, mouse_x, mouse_y);
            backend.swap_buffers(); // Blocks on vblank when swap control is available.
        }
    } catch (const std::exception &e) {
        std::fprintf(stderr, "livewall: %s\n", e.what());
        return 1;
    }
    return 0;
}
