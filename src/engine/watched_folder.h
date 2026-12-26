#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <utility>
#include <vector>

namespace torrent {

// Finds .torrent files that are put into a folder. Call poll() every few seconds, and answer each
// file with added() or failed(). It looks at the folder itself instead of waiting for system
// events, because those are not sent for network folders.
class WatchedFolder {
public:
    explicit WatchedFolder(std::filesystem::path folder) : folder_(std::move(folder)) {}

    [[nodiscard]] const std::filesystem::path& folder() const { return folder_; }

    // Files that are ready to add, in name order. A file is ready once it has not changed since
    // the previous poll, so that a file that is still being copied is left alone. Subfolders are
    // not searched. Throws EngineError if the folder cannot be read.
    [[nodiscard]] std::vector<std::filesystem::path> poll();

    // Renames the file to end in ".added", so that it is not added again after a restart. If that
    // is not allowed, the file is ignored until it changes or the app restarts, and this returns
    // false.
    bool added(const std::filesystem::path& file);

    // Ignores the file until it changes or the app restarts.
    void failed(const std::filesystem::path& file);

private:
    struct Seen {
        std::uintmax_t size = 0;
        std::filesystem::file_time_type changed;
        bool ignored = false;
    };

    std::filesystem::path folder_;
    std::map<std::filesystem::path, Seen> seen_;
};

} // namespace torrent
