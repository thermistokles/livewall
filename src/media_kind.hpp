// Tells video files from shader files by name.
#pragma once

#include <string_view>

namespace livewall {

enum class MediaKind { Shader, Video };

// Video if the file name ends in a known video extension (in any case), otherwise
// Shader. Looks only at the name, not at the file.
MediaKind media_kind(std::string_view path);

} // namespace livewall
