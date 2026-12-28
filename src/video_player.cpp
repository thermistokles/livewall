#include "video_player.hpp"

#include <mpv/client.h>
#include <mpv/render_gl.h>

#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <system_error>

namespace livewall {

namespace {

struct Option {
    const char *name;
    const char *value;
};

constexpr Option kOptions[] = {
    {"vo", "libmpv"}, // Draw through the render API instead of opening a window.
    // Hardware decoding with the decoders mpv considers reliable; software otherwise.
    {"hwdec", "auto-safe"},
    {"loop-file", "inf"},
    {"panscan", "1.0"}, // Fill the screen and crop, rather than add black bars.
    {"aid", "no"},
    {"sid", "no"},
    {"osd-level", "0"},
    {"ytdl", "no"},
    {"load-scripts", "no"},
    {"stop-screensaver", "no"},
    // Hand over frames when they are due. By default they come early, for callers
    // that let mpv wait for the right moment inside the render call.
    {"video-timing-offset", "0"},
};

// Identifies the hwdec-current property in property change events.
constexpr std::uint64_t kHwdecProperty = 1;

void check(int status, const std::string &what) {
    if (status < 0) {
        throw std::runtime_error(what + ": " + mpv_error_string(status));
    }
}

struct HandleDeleter {
    void operator()(mpv_handle *h) const { mpv_terminate_destroy(h); }
};

struct RenderContextDeleter {
    void operator()(mpv_render_context *c) const { mpv_render_context_free(c); }
};

} // namespace

struct VideoPlayer::Impl {
    std::string path;
    VideoOptions options;

    // Set from an mpv thread. Declared before the mpv handles so that it outlives them.
    std::mutex mutex;
    std::condition_variable updated;
    bool update_pending = false;

    // The render context has to go before the handle: members are destroyed in reverse.
    std::unique_ptr<mpv_handle, HandleDeleter> mpv;
    std::unique_ptr<mpv_render_context, RenderContextDeleter> render_context;

    // Called on mpv's threads for new frames. No mpv calls are allowed in here.
    static void on_update(void *self) {
        auto &s = *static_cast<Impl *>(self);
        {
            const std::lock_guard lock(s.mutex);
            s.update_pending = true;
        }
        s.updated.notify_one();
    }

    static void *proc_address(void *self, const char *name) {
        return static_cast<Impl *>(self)->options.gl_proc_address(name);
    }
};

VideoPlayer::VideoPlayer(const std::string &path, const VideoOptions &options)
    : impl_(std::make_unique<Impl>()) {
    Impl &s = *impl_;
    s.path = path;
    s.options = options;

    // mpv would also take directories, playlists and URLs; only accept plain files. An
    // absolute path cannot be mistaken for a URL.
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error) || !std::ifstream(path)) {
        throw std::runtime_error("cannot open " + path);
    }
    const std::string absolute_path = std::filesystem::absolute(path).string();

    s.mpv.reset(mpv_create());
    if (!s.mpv) {
        throw std::runtime_error("cannot create an mpv player");
    }
    for (const Option &option : kOptions) {
        check(mpv_set_option_string(s.mpv.get(), option.name, option.value),
              std::string("cannot set mpv option ") + option.name);
    }
    check(mpv_initialize(s.mpv.get()), "cannot start mpv");
    if (options.verbose) {
        check(mpv_observe_property(s.mpv.get(), kHwdecProperty, "hwdec-current", MPV_FORMAT_STRING),
              "cannot watch the mpv decoder");
    }

    mpv_opengl_init_params gl_params{};
    gl_params.get_proc_address = Impl::proc_address;
    gl_params.get_proc_address_ctx = &s;
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_OPENGL)},
        {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl_params},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
    mpv_render_context *context = nullptr;
    check(mpv_render_context_create(&context, s.mpv.get(), params), "cannot set up mpv rendering");
    s.render_context.reset(context);
    mpv_render_context_set_update_callback(context, Impl::on_update, &s);

    // The render thread must not wait for the mpv core, which may itself be waiting for a
    // frame to be drawn. So everything from here on uses the asynchronous calls.
    const char *command[] = {"loadfile", absolute_path.c_str(), nullptr};
    check(mpv_command_async(s.mpv.get(), 0, command), "cannot play " + path);
}

VideoPlayer::~VideoPlayer() = default;

void VideoPlayer::process_events() {
    Impl &s = *impl_;
    for (;;) {
        const mpv_event *event = mpv_wait_event(s.mpv.get(), 0);
        switch (event->event_id) {
        case MPV_EVENT_NONE:
            return;
        case MPV_EVENT_COMMAND_REPLY:
        case MPV_EVENT_SET_PROPERTY_REPLY:
            check(event->error, "mpv request failed");
            break;
        case MPV_EVENT_END_FILE: {
            // The file loops forever, so it only ends when something is wrong.
            const auto *end = static_cast<const mpv_event_end_file *>(event->data);
            if (end->reason == MPV_END_FILE_REASON_ERROR) {
                check(end->error, "cannot play " + s.path);
            }
            throw std::runtime_error("playback of " + s.path + " ended unexpectedly");
        }
        case MPV_EVENT_SHUTDOWN:
            throw std::runtime_error("mpv shut down unexpectedly");
        case MPV_EVENT_PROPERTY_CHANGE: {
            const auto *property = static_cast<const mpv_event_property *>(event->data);
            if (event->reply_userdata == kHwdecProperty && property->format == MPV_FORMAT_STRING) {
                const char *decoder = *static_cast<char **>(property->data);
                const bool software = std::strcmp(decoder, "no") == 0;
                std::fprintf(stderr, "livewall: video decoding: %s\n",
                             software ? "software" : decoder);
            }
            break;
        }
        default:
            break;
        }
    }
}

void VideoPlayer::set_paused(bool paused) {
    int flag = paused ? 1 : 0;
    check(mpv_set_property_async(impl_->mpv.get(), 0, "pause", MPV_FORMAT_FLAG, &flag),
          "cannot pause or resume the video");
}

bool VideoPlayer::frame_ready() {
    return (mpv_render_context_update(impl_->render_context.get()) & MPV_RENDER_UPDATE_FRAME) != 0;
}

void VideoPlayer::wait_for_frame(Clock::time_point deadline) {
    Impl &s = *impl_;
    std::unique_lock lock(s.mutex);
    s.updated.wait_until(lock, deadline, [&s] { return s.update_pending; });
    s.update_pending = false;
}

void VideoPlayer::render(int width, int height) {
    mpv_opengl_fbo framebuffer{};
    framebuffer.fbo = 0;
    framebuffer.w = width;
    framebuffer.h = height;
    int flip_y = 1; // The default framebuffer has its origin at the bottom left.
    int block = 0;  // The caller does the pacing.
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_OPENGL_FBO, &framebuffer},
        {MPV_RENDER_PARAM_FLIP_Y, &flip_y},
        {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &block},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
    check(mpv_render_context_render(impl_->render_context.get(), params), "cannot draw the video");
}

} // namespace livewall
