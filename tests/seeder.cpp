#include "seeder.h"

#include <libtorrent/add_torrent_params.hpp>
#include <libtorrent/alert_types.hpp>
#include <libtorrent/load_torrent.hpp>
#include <libtorrent/magnet_uri.hpp>
#include <libtorrent/session_params.hpp>
#include <libtorrent/settings_pack.hpp>
#include <libtorrent/torrent_handle.hpp>
#include <libtorrent/torrent_info.hpp>
#include <libtorrent/torrent_status.hpp>

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <fstream>
#include <iterator>
#include <random>
#include <thread>

namespace lt = libtorrent;
namespace fs = std::filesystem;

TempFolder::TempFolder() {
    static std::atomic<int> count = 0;
    std::random_device random;
    path_ = fs::temp_directory_path() /
            ("torrent-test-" + std::to_string(random()) + "-" + std::to_string(count++));
    fs::create_directories(path_);
}

TempFolder::~TempFolder() {
    std::error_code ignored;
    fs::remove_all(path_, ignored);
}

std::string read_file(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

void write_file(const fs::path& path, const std::string& content) {
    fs::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    file << content;
    REQUIRE(file.good());
}

std::string utf8(const fs::path& path) {
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

std::string sample_data(std::size_t size) {
    std::mt19937 random(42); // NOLINT: the same bytes every run is the point
    std::string data(size, '\0');
    for (char& byte : data) {
        byte = static_cast<char>(random() & 0xFF);
    }
    return data;
}

int free_port() {
    std::random_device random;
    std::uniform_int_distribution<int> port(20'000, 30'000); // below the ports systems hand out
    return port(random);
}

std::string local_address() {
    return "127.0.0.1:" + std::to_string(free_port());
}

namespace {

// Why the session could not listen, for the test report.
std::string listen_errors(lt::session& session) {
    std::vector<lt::alert*> alerts;
    session.pop_alerts(&alerts);
    std::string errors;
    for (const lt::alert* alert : alerts) {
        if (lt::alert_cast<lt::listen_failed_alert>(alert) != nullptr) {
            errors += alert->message() + "\n";
        }
    }
    return errors;
}

lt::session_params local_only() {
    lt::settings_pack settings;
    settings.set_str(lt::settings_pack::listen_interfaces, local_address());
    settings.set_bool(lt::settings_pack::enable_dht, false);
    settings.set_bool(lt::settings_pack::enable_lsd, false);
    settings.set_bool(lt::settings_pack::enable_upnp, false);
    settings.set_bool(lt::settings_pack::enable_natpmp, false);
    return lt::session_params(settings);
}

} // namespace

Seeder::Seeder(const Files& files, lt::create_flags_t flags) : session_(local_only()) {
    const bool listening = session_.listen_port() != 0;
    INFO(listen_errors(session_));
    REQUIRE(listening);

    std::vector<lt::create_file_entry> entries;
    for (const auto& [name, content] : files) {
        const std::string inside = "sample/" + name;
        write_file(folder_.path() / fs::path(std::u8string(inside.begin(), inside.end())), content);
        entries.emplace_back(inside, static_cast<std::int64_t>(content.size()));
    }
    lt::create_torrent creator(std::move(entries), 16 * 1024, flags);
    lt::set_piece_hashes(creator, utf8(folder_.path()));
    const std::vector<char> data = creator.generate_buf();
    write_file(folder_.path() / "sample.torrent", {data.begin(), data.end()});

    lt::add_torrent_params params = lt::load_torrent_buffer(data);
    params.save_path = utf8(folder_.path());
    params.flags &= ~(lt::torrent_flags::auto_managed | lt::torrent_flags::paused);
    magnet_ = lt::make_magnet_uri(params);
    const lt::torrent_handle handle = session_.add_torrent(std::move(params));

    // Until the files are checked, the session turns peers away, and they retry only a minute
    // later.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (!handle.status().is_seeding) {
        REQUIRE(std::chrono::steady_clock::now() < deadline);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

std::string Seeder::address() const {
    return "127.0.0.1:" + std::to_string(session_.listen_port());
}

TEST_CASE("port 0 probe", "[.][probe]") {
    for (int i = 0; i < 8; ++i) {
        lt::settings_pack settings;
        settings.set_str(lt::settings_pack::listen_interfaces, "127.0.0.1:0");
        settings.set_int(lt::settings_pack::alert_mask, lt::alert_category::all);
        lt::session session{lt::session_params(settings)};
        const int port = session.listen_port();
        std::this_thread::sleep_for(std::chrono::seconds(1));
        std::vector<lt::alert*> alerts;
        session.pop_alerts(&alerts);
        std::string log;
        for (const lt::alert* alert : alerts) {
            const std::string message = alert->message();
            if (message.find("isten") != std::string::npos ||
                message.find("bind") != std::string::npos) {
                log += message + "\n";
            }
        }
        WARN("port " << port << ", later " << session.listen_port() << "\n" << log);
    }
}
