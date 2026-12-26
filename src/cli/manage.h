#pragma once

#include <functional>
#include <string>
#include <vector>

namespace CLI {
class App;
}

namespace torrent::cli {

// Adds the commands that manage the torrents of the background service. A command stores what to
// run in `action`, which returns the exit code and throws std::exception on failure.
void add_manage_commands(CLI::App& app, std::function<int()>& action);

// Reads "0,2-4" as 0, 2, 3 and 4. Throws std::invalid_argument.
std::vector<int> parse_indexes(const std::string& text);

// Reads "500K", "1.5M" or "none" as bytes per second. Throws std::invalid_argument.
int parse_speed(const std::string& text);

} // namespace torrent::cli
