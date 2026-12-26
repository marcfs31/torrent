#pragma once

namespace torrent::cli {

enum class Stream { output, error };

// Whether the stream is a terminal where text can be redrawn in place.
bool use_terminal(Stream stream);

// How many lines the terminal shows.
int terminal_height();

} // namespace torrent::cli
