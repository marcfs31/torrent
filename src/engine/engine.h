#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace torrent {

class EngineError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

struct EngineOptions {
    // Addresses and ports to accept peers on, in libtorrent's format.
    std::string listen = "0.0.0.0:6881,[::]:6881";
    // Finds peers without a tracker, through DHT, the local network and router port mapping.
    // Off, the engine contacts only trackers and the peers it is given.
    bool discovery = true;
    // Bytes per second for all torrents together, 0 for no limit.
    int download_limit = 0;
    int upload_limit = 0;
};

// Bytes per second, 0 for no limit.
struct SpeedLimits {
    int download = 0;
    int upload = 0;

    bool operator==(const SpeedLimits&) const = default;
};

// How many torrents run at once, 0 for no limit. The others wait for their turn. Torrents that
// have not moved any data for a while do not count, so that they cannot block the queue.
struct QueueLimits {
    int downloads = 0;
    int seeds = 0;

    bool operator==(const QueueLimits&) const = default;
};

struct AddOptions {
    std::filesystem::path folder;
    // Extra peers to connect to, as "address:port" or "[address]:port".
    std::vector<std::string> peers = {};
    // Indexes of the files to download, or every file if not set. For a magnet link they are only
    // accepted after a preview, because its files are unknown before that.
    std::optional<std::vector<int>> wanted_files = std::nullopt;
    bool paused = false;
};

enum class State {
    fetching_metadata,
    checking,
    queued, // waits for its turn
    downloading,
    finished, // and seeding
    paused,
    failed
};

struct Status {
    State state = State::fetching_metadata;
    std::string name; // UTF-8 and not safe to print, see printable()
    std::string error;
    std::string folder;
    bool finished = false; // every wanted file is complete, whatever the state
    std::int64_t done_bytes = 0;
    std::int64_t total_bytes = 0;
    std::int64_t downloaded_bytes = 0; // since it was added
    std::int64_t uploaded_bytes = 0;
    int download_rate = 0; // bytes per second
    int upload_rate = 0;
    int peers = 0;
    double progress = 0;       // 0 to 1
    std::int64_t added_at = 0; // seconds since 1970
    std::int64_t seeding_seconds = 0;
    int queue_position = -1; // 0 is the first, -1 for a torrent that has nothing left to download
};

struct FileStatus {
    int index = 0;
    std::string path; // UTF-8, relative to the folder, with / between folders
    std::int64_t size = 0;
    std::int64_t done_bytes = 0;
    bool wanted = true;
};

struct PeerStatus {
    std::string address;
    std::string client;
    double progress = 0;
    int download_rate = 0;
    int upload_rate = 0;
};

// Downloads one or more torrents. This is the only part of the app that uses libtorrent.
// Not safe to use from several threads at once. Functions that take an id throw EngineError if
// there is no such torrent.
class Engine {
public:
    // The info hash in hex. It stays the same between runs.
    using Id = std::string;

    // A magnet link, the path of a .torrent file, or the contents of one.
    using Source = std::variant<std::string, std::vector<char>>;

    // The name and files in a torrent.
    struct Contents {
        Id id;
        std::string name;
        std::vector<FileStatus> files;
    };

    // What happened since the last poll().
    struct Events {
        // The torrents that changed since the last refresh().
        std::vector<std::pair<Id, Status>> changed;
        // Data to store and give to load() on the next run.
        std::vector<std::pair<Id, std::vector<char>>> to_store;
        // Torrents and previews whose name and files are now known.
        std::vector<Id> got_details;
        // Answers to remove(). The text says why files could not be deleted, or is empty.
        std::vector<std::pair<Id, std::string>> removed;
    };

    explicit Engine(const EngineOptions& options = {});
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    void set_options(const EngineOptions& options);

    // Throws EngineError.
    Id add(const Source& source, const AddOptions& options);

    // Brings back a torrent from an earlier run. Throws EngineError if the data is damaged.
    void load(const Id& id, const std::vector<char>& data);

    // Reads what a source holds without adding it. For a magnet link that is not known yet this
    // starts to look for its details, and the contents come from preview_contents() once poll()
    // reports them.
    Id open_preview(const Source& source, const std::vector<std::string>& peers);
    [[nodiscard]] std::optional<Contents> preview_contents(const Id& id) const;
    void close_preview(const Id& id);

    [[nodiscard]] bool contains(const Id& id) const;
    [[nodiscard]] Status status(const Id& id) const;
    [[nodiscard]] std::vector<std::pair<Id, Status>> statuses() const;

    // A paused torrent stays paused in the next run. Resuming also retries one that failed.
    void pause(const Id& id);
    void resume(const Id& id);

    void set_queue_limits(const QueueLimits& limits);
    // Moves a download to this place, or to the last one if there are fewer. Does nothing to a
    // torrent that has nothing left to download.
    void move_in_queue(const Id& id, int position);
    // For one torrent, on top of the limits for all of them. Kept in the next run.
    void set_speed_limits(const Id& id, const SpeedLimits& limits);
    [[nodiscard]] SpeedLimits speed_limits(const Id& id) const;
    // For all torrents together. Replaces those in the options.
    void set_speed_limits(const SpeedLimits& limits);
    // Stops all transfers without changing which torrents are paused.
    void set_all_paused(bool paused);

    // Deleting files is finished once poll() reports it.
    void remove(const Id& id, bool delete_files);

    // Empty until the torrent details are known.
    [[nodiscard]] std::vector<FileStatus> files(const Id& id) const;
    void set_wanted_files(const Id& id, const std::vector<int>& indexes);
    [[nodiscard]] std::vector<PeerStatus> peers(const Id& id) const;

    // Full UTF-8 paths of the files, empty until the torrent details are known.
    [[nodiscard]] std::vector<std::string> file_paths(const Id& id) const;

    // Asks for the changes that a later poll() returns.
    void refresh();
    [[nodiscard]] Events poll();
    // Called when poll() has something to return, from another thread. It must not use the engine.
    void set_notify(const std::function<void()>& notify);

    // Asks for the data of torrents that changed since they were last stored.
    void save_changed();
    // Whether data that was asked for has yet to come from poll().
    [[nodiscard]] bool is_saving() const;

    // Waits until everything downloaded so far is on disk. False if that took too long.
    // Drops other events, so do not mix it with poll().
    [[nodiscard]] bool flush(const Id& id, std::chrono::milliseconds timeout);

    // Reads the files back from disk and checks them again. Damaged parts are downloaded again,
    // so follow status() until it is finished.
    void recheck(const Id& id);

    // The port peers can connect to, or 0 if there is none.
    [[nodiscard]] int listen_port() const;

    [[nodiscard]] static std::string library_version();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace torrent
