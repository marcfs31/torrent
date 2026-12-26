#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace CLI {
class App;
}

namespace torrent::cli {

// Adds the commands that manage the torrents of the background service. A command stores what to
// run in `action`, which returns the exit code and throws std::exception on failure.
void add_manage_commands(CLI::App& app, std::function<int()>& action);

// Adds the commands for the queue, the schedule and the limits of one torrent.
void add_rules_commands(CLI::App& app, std::function<int()>& action);

// Reads "0,2-4" as 0, 2, 3 and 4. Throws std::invalid_argument.
std::vector<int> parse_indexes(const std::string& text);

// Reads "500K", "1.5M" or "none" as bytes per second. Throws std::invalid_argument.
int parse_speed(const std::string& text);

// Reads "mon-fri,sun" or "daily" as days in order, where 0 is Monday. Throws
// std::invalid_argument.
std::vector<int> parse_days(const std::string& text);

// Reads "09:30" as minutes since midnight, up to "24:00". Throws std::invalid_argument.
int parse_time(const std::string& text);

// Reads "90m", "12h", "2d" or "none" as minutes. Throws std::invalid_argument.
std::optional<int> parse_minutes(const std::string& text);

// Reads "1.5" or "none". Throws std::invalid_argument.
std::optional<double> parse_ratio(const std::string& text);

} // namespace torrent::cli
