#include "engine/watched_folder.h"

#include "engine/engine.h"

#include <algorithm>
#include <string>
#include <system_error>
#include <utility>

namespace fs = std::filesystem;

namespace torrent {

namespace {

bool is_torrent_file(const fs::path& path) {
    // Compared as UTF-8, because path::string() can fail on Windows.
    std::u8string extension = path.extension().u8string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](char8_t c) {
        return c >= u8'A' && c <= u8'Z' ? static_cast<char8_t>(c - u8'A' + u8'a') : c;
    });
    return extension == u8".torrent";
}

} // namespace

std::vector<fs::path> WatchedFolder::poll() {
    std::error_code error;
    fs::directory_iterator entry(folder_, error);
    if (error) {
        throw EngineError("Could not read the watched folder: " + error.message());
    }

    std::vector<fs::path> ready;
    std::map<fs::path, Seen> seen;
    while (entry != fs::directory_iterator()) {
        const fs::path path = entry->path();
        // One file that cannot be read should not hide the others.
        std::error_code file_error;
        if (is_torrent_file(path) && entry->is_regular_file(file_error) && !file_error) {
            Seen now;
            // Asked of the file, because the folder listing can be out of date on Windows.
            now.size = fs::file_size(path, file_error);
            if (!file_error) {
                now.changed = fs::last_write_time(path, file_error);
            }
            if (!file_error) {
                const auto before = seen_.find(path);
                const bool same = before != seen_.end() && before->second.size == now.size &&
                                  before->second.changed == now.changed;
                now.ignored = same && before->second.ignored;
                if (same && !now.ignored && now.size > 0) {
                    ready.push_back(path);
                }
                seen.emplace(path, now);
            }
        }
        entry.increment(error);
        if (error) {
            throw EngineError("Could not read the watched folder: " + error.message());
        }
    }
    seen_ = std::move(seen);
    std::sort(ready.begin(), ready.end());
    return ready;
}

bool WatchedFolder::added(const fs::path& file) {
    // Never replaces an older file with the same name.
    for (int number = 1; number <= 1000; ++number) {
        fs::path target = file;
        target += number == 1 ? ".added" : "." + std::to_string(number) + ".added";
        std::error_code error;
        const bool taken = fs::symlink_status(target, error).type() != fs::file_type::not_found;
        if (taken) {
            continue;
        }
        fs::rename(file, target, error);
        if (error) {
            break;
        }
        seen_.erase(file);
        return true;
    }
    failed(file);
    return false;
}

void WatchedFolder::failed(const fs::path& file) {
    if (const auto found = seen_.find(file); found != seen_.end()) {
        found->second.ignored = true;
    }
}

} // namespace torrent
