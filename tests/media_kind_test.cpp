// Unit tests for telling videos from shaders. Run with `ctest --test-dir build`.

#include "media_kind.hpp"

#include <cstdio>

using namespace livewall;

namespace {

int g_failures = 0;

void check(bool ok, const char *what) {
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++g_failures;
    }
}

} // namespace

int main() {
    check(media_kind("waves.mp4") == MediaKind::Video, "mp4 is a video");
    check(media_kind("/home/me/Videos/waves.webm") == MediaKind::Video, "full path");
    check(media_kind("WAVES.MKV") == MediaKind::Video, "upper-case extension");
    check(media_kind("waves.final.mov") == MediaKind::Video, "only the last extension counts");

    check(media_kind("shaders/plasma.frag") == MediaKind::Shader, "frag is a shader");
    check(media_kind("plasma.glsl") == MediaKind::Shader, "glsl is a shader");
    check(media_kind("plasma") == MediaKind::Shader, "no extension is a shader");
    check(media_kind("mp4") == MediaKind::Shader, "a bare name is not an extension");
    check(media_kind("clips.mp4/plasma") == MediaKind::Shader, "dots in directories are ignored");
    check(media_kind("waves.mp4.frag") == MediaKind::Shader, "video extension in the middle");
    check(media_kind("waves.") == MediaKind::Shader, "empty extension");
    check(media_kind("") == MediaKind::Shader, "empty path");

    if (g_failures == 0) {
        std::printf("all media kind tests passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
