#include "media_kind.hpp"

#include <algorithm>
#include <array>
#include <string>

namespace livewall {

namespace {

constexpr std::array<std::string_view, 14> kVideoExtensions{"avi", "flv", "gif",  "m2ts", "m4v",
                                                            "mkv", "mov", "mp4",  "mpeg", "mpg",
                                                            "ogv", "ts",  "webm", "wmv"};

} // namespace

MediaKind media_kind(std::string_view path) {
    const std::size_t slash = path.rfind('/');
    const std::string_view name = slash == std::string_view::npos ? path : path.substr(slash + 1);
    const std::size_t dot = name.rfind('.');
    if (dot == std::string_view::npos) {
        return MediaKind::Shader;
    }

    std::string extension(name.substr(dot + 1));
    for (char &c : extension) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    const bool video = std::find(kVideoExtensions.begin(), kVideoExtensions.end(), extension) !=
                       kVideoExtensions.end();
    return video ? MediaKind::Video : MediaKind::Shader;
}

} // namespace livewall
