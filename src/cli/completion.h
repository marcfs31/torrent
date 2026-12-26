#pragma once

#include "protocol/types.h"

#include <functional>
#include <string>
#include <vector>

namespace CLI {
class App;
}

namespace torrent::cli {

// Adds "torrent completion", which prints the script for a shell.
void add_completion_command(CLI::App& app, std::function<int()>& action);

// The scripts run "torrent __complete =<word> <words before it>...". The first is the word at the
// cursor. It has a "=" in front because some shells drop empty arguments.
constexpr auto complete_command = "__complete";

// Prints a line for each way to go on: the full word, and after a tab what it means. Or a single
// line, which leaves it to the shell: ":files" for .torrent files, or ":folders".
int complete(const CLI::App& app, const std::vector<std::string>& arguments);

// The same, without a service to ask. `torrents` is only called to complete an id.
std::vector<std::string> completions(const CLI::App& app, const std::string& word,
                                     const std::vector<std::string>& before,
                                     const std::function<QList<api::Torrent>()>& torrents);

} // namespace torrent::cli
