#pragma once

#include <string>
#include <vector>

namespace torrent::cli {

struct GetOptions {
    std::string source;
    std::string folder = ".";
    std::vector<std::string> peers;
    bool verify = false;
    bool no_discovery = false;
};

// Downloads one torrent in this process, without the background service. Returns the exit code.
int get(const GetOptions& options);

} // namespace torrent::cli
