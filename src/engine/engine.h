#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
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
};

struct AddOptions {
    std::filesystem::path folder;
    // Extra peers to connect to, as "address:port" or "[address]:port".
    std::vector<std::string> peers;
};

enum class State { fetching_metadata, checking, downloading, finished, failed };

struct Status {
    State state = State::fetching_metadata;
    std::string name; // UTF-8 and not safe to print, see printable()
    std::string error;
    std::int64_t done_bytes = 0;
    std::int64_t total_bytes = 0;
    int download_rate = 0; // bytes per second
    int upload_rate = 0;
    int peers = 0;
    double progress = 0; // 0 to 1
};

// Downloads one or more torrents. This is the only part of the app that uses libtorrent.
// Not safe to use from several threads at once.
class Engine {
public:
    using Id = std::size_t;

    explicit Engine(const EngineOptions& options = {});
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    // Accepts a magnet link or the path of a .torrent file. Throws EngineError.
    Id add(const std::string& source, const AddOptions& options);

    [[nodiscard]] Status status(Id id) const;

    // Full UTF-8 paths of the files, empty until the torrent details are known.
    [[nodiscard]] std::vector<std::string> file_paths(Id id) const;

    // Waits until everything downloaded so far is on disk. False if that took too long.
    [[nodiscard]] bool flush(Id id, std::chrono::milliseconds timeout);

    // Reads the files back from disk and checks them again. Damaged parts are downloaded again,
    // so follow status() until it is finished.
    void recheck(Id id);

    // The port peers can connect to, or 0 if there is none.
    [[nodiscard]] int listen_port() const;

    [[nodiscard]] static std::string library_version();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace torrent
