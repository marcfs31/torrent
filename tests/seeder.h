#pragma once

#include <libtorrent/create_torrent.hpp>
#include <libtorrent/session.hpp>

#include <filesystem>
#include <map>
#include <string>

// A folder that is deleted at the end of the test.
class TempFolder {
public:
    TempFolder();
    ~TempFolder();
    TempFolder(const TempFolder&) = delete;
    TempFolder& operator=(const TempFolder&) = delete;
    [[nodiscard]] const std::filesystem::path& path() const { return path_; }

private:
    std::filesystem::path path_;
};

std::string read_file(const std::filesystem::path& path);
void write_file(const std::filesystem::path& path, const std::string& content);
std::string utf8(const std::filesystem::path& path);

// Repeatable bytes that do not compress or repeat between pieces.
std::string sample_data(std::size_t size);

// Where a test session listens: this computer only, on a random port. Port 0 fails now and then
// on Windows: libtorrent needs the TCP port the system picks for UDP too, and Windows can have
// blocks of UDP ports reserved in that range.
std::string local_address();
// Only the port of such an address.
int free_port();

// Path inside the torrent, and content.
using Files = std::map<std::string, std::string>;

// A peer on this computer that shares files, so that tests never use the internet.
class Seeder {
public:
    // Shares `files` as a torrent called "sample".
    explicit Seeder(const Files& files, libtorrent::create_flags_t flags = {});

    [[nodiscard]] std::string address() const;
    [[nodiscard]] std::string magnet() const { return magnet_; }
    [[nodiscard]] std::string torrent_file() const {
        return utf8(folder_.path() / "sample.torrent");
    }

private:
    TempFolder folder_;
    std::string magnet_;
    libtorrent::session session_;
};
