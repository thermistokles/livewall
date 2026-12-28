// Plays a video file in an endless loop, drawn with OpenGL through libmpv.
#pragma once

#include <chrono>
#include <memory>
#include <string>

namespace livewall {

struct VideoOptions {
    // Looks up an OpenGL function by name. Comes from the windowing backend.
    void *(*gl_proc_address)(const char *name) = nullptr;
    // Report on stderr which decoder is used.
    bool verbose = false;
};

// Muted, and scaled to fill the drawable, cropping what does not fit. mpv decodes and
// keeps time on its own threads; the caller asks when a frame is ready and draws it.
class VideoPlayer {
  public:
    using Clock = std::chrono::steady_clock;

    // Needs a current OpenGL context, which must outlive the player. Throws
    // std::runtime_error if the file cannot be opened or mpv cannot start.
    VideoPlayer(const std::string &path, const VideoOptions &options);
    ~VideoPlayer();

    VideoPlayer(const VideoPlayer &) = delete;
    VideoPlayer &operator=(const VideoPlayer &) = delete;

    // Handles pending mpv events. Loading happens in the background, so a file that
    // is not a playable video is reported here, as std::runtime_error.
    void process_events();

    // Stops or continues playback, and with it decoding.
    void set_paused(bool paused);

    // True if there is a new frame to draw.
    bool frame_ready();

    // Sleeps until mpv may have a new frame, or until `deadline`.
    void wait_for_frame(Clock::time_point deadline);

    // Draws the current frame into the default framebuffer.
    void render(int width, int height);

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace livewall
