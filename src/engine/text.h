#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace torrent {

// Makes text from a torrent safe to print. Names come from strangers and can hold
// terminal escape sequences or direction overrides that disguise a file name.
std::string printable(std::string_view utf8);

// "1.5 MiB"
std::string format_bytes(std::int64_t bytes);

} // namespace torrent
