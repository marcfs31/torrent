#include "engine/engine.h"

#include <libtorrent/add_torrent_params.hpp>
#include <libtorrent/alert_types.hpp>
#include <libtorrent/fingerprint.hpp>
#include <libtorrent/load_torrent.hpp>
#include <libtorrent/magnet_uri.hpp>
#include <libtorrent/session.hpp>
#include <libtorrent/session_params.hpp>
#include <libtorrent/settings_pack.hpp>
#include <libtorrent/torrent_handle.hpp>
#include <libtorrent/torrent_info.hpp>
#include <libtorrent/torrent_status.hpp>
#include <libtorrent/version.hpp>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <fstream>
#include <string_view>
#include <system_error>

namespace lt = libtorrent;

namespace torrent {

namespace {

std::string to_utf8(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

std::filesystem::path from_utf8(const std::string& text) {
    return {std::u8string(text.begin(), text.end())};
}

bool starts_with_ignoring_case(std::string_view text, std::string_view prefix) {
    return text.size() >= prefix.size() &&
           std::equal(prefix.begin(), prefix.end(), text.begin(), [](char a, char b) {
               return a == std::tolower(static_cast<unsigned char>(b));
           });
}

std::vector<char> read_torrent_file(const std::string& source) {
    const std::filesystem::path path = from_utf8(source);
    const lt::load_torrent_limits limits;
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error)) {
        throw EngineError("There is no such file.");
    }
    const auto size = std::filesystem::file_size(path, error);
    if (error) {
        throw EngineError("Could not read the file: " + error.message());
    }
    if (size > static_cast<std::uintmax_t>(limits.max_buffer_size)) {
        throw EngineError("The file is too large to be a .torrent file.");
    }
    std::vector<char> data(static_cast<std::size_t>(size));
    std::ifstream file(path, std::ios::binary);
    if (!file.read(data.data(), static_cast<std::streamsize>(data.size()))) {
        throw EngineError("Could not read the file.");
    }
    return data;
}

lt::add_torrent_params parse(const std::string& source) {
    lt::error_code error;
    if (starts_with_ignoring_case(source, "magnet:")) {
        auto params = lt::parse_magnet_uri(source, error);
        if (error) {
            throw EngineError("The magnet link is not valid: " + error.message());
        }
        return params;
    }
    if (starts_with_ignoring_case(source, "http://") ||
        starts_with_ignoring_case(source, "https://")) {
        throw EngineError("Web links are not supported yet. Download the .torrent file first.");
    }
    const std::vector<char> data = read_torrent_file(source);
    auto params = lt::load_torrent_buffer(data, error, {});
    if (error) {
        throw EngineError("The .torrent file is not valid: " + error.message());
    }
    return params;
}

lt::tcp::endpoint parse_peer(const std::string& text) {
    const auto colon = text.rfind(':');
    if (colon != std::string::npos) {
        std::string host = text.substr(0, colon);
        if (host.size() > 2 && host.front() == '[' && host.back() == ']') {
            host = host.substr(1, host.size() - 2);
        }
        std::uint16_t port = 0;
        const char* const end = text.data() + text.size();
        const auto parsed = std::from_chars(text.data() + colon + 1, end, port);
        lt::error_code error;
        const auto address = lt::make_address(host, error);
        if (!error && parsed.ec == std::errc() && parsed.ptr == end && port != 0) {
            return {address, port};
        }
    }
    throw EngineError("\"" + text + "\" is not a peer address. Use the form 192.0.2.1:6881.");
}

State to_state(const lt::torrent_status& status) {
    if (status.errc) {
        return State::failed;
    }
    switch (status.state) {
    case lt::torrent_status::downloading_metadata:
        return State::fetching_metadata;
    case lt::torrent_status::checking_files:
    case lt::torrent_status::checking_resume_data:
        return State::checking;
    case lt::torrent_status::finished:
    case lt::torrent_status::seeding:
        return State::finished;
    default:
        return State::downloading;
    }
}

lt::session_params make_params(const EngineOptions& options) {
    lt::settings_pack settings;
    settings.set_str(lt::settings_pack::user_agent, "Torrent/" TORRENT_APP_VERSION);
    settings.set_str(lt::settings_pack::peer_fingerprint, lt::generate_fingerprint("TQ", 0, 1));
    settings.set_str(lt::settings_pack::listen_interfaces, options.listen);
    settings.set_int(lt::settings_pack::alert_mask,
                     lt::alert_category::error | lt::alert_category::storage);
    for (const int setting : {lt::settings_pack::enable_dht, lt::settings_pack::enable_lsd,
                              lt::settings_pack::enable_upnp, lt::settings_pack::enable_natpmp}) {
        settings.set_bool(setting, options.discovery);
    }
    settings.set_int(lt::settings_pack::active_downloads, -1);
    settings.set_int(lt::settings_pack::active_seeds, -1);
    settings.set_int(lt::settings_pack::active_limit, -1);
    return lt::session_params(settings);
}

} // namespace

struct Engine::Impl {
    explicit Impl(const EngineOptions& options) : session(make_params(options)) {}

    lt::session session;
    std::vector<lt::torrent_handle> torrents;
};

Engine::Engine(const EngineOptions& options) : impl_(std::make_unique<Impl>(options)) {}
Engine::~Engine() = default;

Engine::Id Engine::add(const std::string& source, const AddOptions& options) {
    lt::add_torrent_params params = parse(source);

    std::error_code folder_error;
    const auto folder = std::filesystem::absolute(options.folder, folder_error);
    if (!folder_error) {
        std::filesystem::create_directories(folder, folder_error);
    }
    if (folder_error) {
        throw EngineError("Could not create the download folder: " + folder_error.message());
    }
    params.save_path = to_utf8(folder);

    for (const std::string& peer : options.peers) {
        params.peers.push_back(parse_peer(peer));
    }
    params.flags |= lt::torrent_flags::auto_managed;
    params.flags |= lt::torrent_flags::duplicate_is_error;

    lt::error_code error;
    lt::torrent_handle handle = impl_->session.add_torrent(std::move(params), error);
    if (error) {
        throw EngineError("Could not add the torrent: " + error.message());
    }
    impl_->torrents.push_back(std::move(handle));
    return impl_->torrents.size() - 1;
}

Status Engine::status(Id id) const {
    const lt::torrent_status from = impl_->torrents.at(id).status(lt::torrent_handle::query_name);
    Status status;
    status.state = to_state(from);
    status.name = from.name;
    if (from.errc) {
        status.error = from.errc.message();
    }
    status.done_bytes = from.total_wanted_done;
    status.total_bytes = from.total_wanted;
    status.download_rate = from.download_payload_rate;
    status.upload_rate = from.upload_payload_rate;
    status.peers = from.num_peers;
    status.progress = from.progress_ppm / 1'000'000.0;
    status.paused =
        (from.flags & lt::torrent_flags::paused) && !(from.flags & lt::torrent_flags::auto_managed);
    status.uploaded_bytes = from.all_time_upload;
    status.seeding_time = from.seeding_duration;
    status.queue_position = static_cast<int>(from.queue_position);
    return status;
}

void Engine::pause(Id id) {
    impl_->torrents.at(id).unset_flags(lt::torrent_flags::auto_managed);
    impl_->torrents.at(id).pause();
}
void Engine::resume(Id id) {
    impl_->torrents.at(id).set_flags(lt::torrent_flags::auto_managed);
}
void Engine::set_speed_limits(const SpeedLimits& limits) {
    lt::settings_pack settings;
    settings.set_int(lt::settings_pack::download_rate_limit, limits.download);
    settings.set_int(lt::settings_pack::upload_rate_limit, limits.upload);
    impl_->session.apply_settings(std::move(settings));
}

void Engine::set_queue_limits(const QueueLimits& limits) {
    const auto or_unlimited = [](int limit) { return limit == 0 ? -1 : limit; };
    lt::settings_pack settings;
    settings.set_int(lt::settings_pack::active_downloads, or_unlimited(limits.downloads));
    settings.set_int(lt::settings_pack::active_seeds, or_unlimited(limits.seeds));
    impl_->session.apply_settings(std::move(settings));
}

void Engine::move_in_queue(Id id, int position) {
    impl_->torrents.at(id).queue_position_set(lt::queue_position_t(std::max(position, 0)));
}

void Engine::set_speed_limits(Id id, const SpeedLimits& limits) {
    const lt::torrent_handle& handle = impl_->torrents.at(id);
    handle.set_download_limit(limits.download);
    handle.set_upload_limit(limits.upload);
}

SpeedLimits Engine::speed_limits(Id id) const {
    const lt::torrent_handle& handle = impl_->torrents.at(id);
    return {std::max(handle.download_limit(), 0), std::max(handle.upload_limit(), 0)};
}

void Engine::set_all_paused(bool paused) {
    if (paused) {
        impl_->session.pause();
    } else {
        impl_->session.resume();
    }
}

std::vector<std::string> Engine::file_paths(Id id) const {
    const lt::torrent_status from = impl_->torrents.at(id).status(
        lt::torrent_handle::query_torrent_file | lt::torrent_handle::query_save_path);
    std::vector<std::string> paths;
    if (const auto info = from.torrent_file.lock()) {
        for (const lt::file_index_t file : info->layout().file_range()) {
            paths.push_back(info->layout().file_path(file, from.save_path));
        }
    }
    return paths;
}

bool Engine::flush(Id id, std::chrono::milliseconds timeout) {
    const lt::torrent_handle& handle = impl_->torrents.at(id);
    std::vector<lt::alert*> alerts;
    impl_->session.pop_alerts(&alerts); // drops old events, so only a new flush counts
    handle.flush_cache();

    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (true) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now());
        if (left.count() <= 0 || !impl_->session.wait_for_alert(left)) {
            return false;
        }
        impl_->session.pop_alerts(&alerts);
        for (const lt::alert* alert : alerts) {
            const auto* flushed = lt::alert_cast<lt::cache_flushed_alert>(alert);
            if (flushed != nullptr && flushed->handle == handle) {
                return true;
            }
        }
    }
}

void Engine::recheck(Id id) {
    impl_->torrents.at(id).force_recheck();
}

int Engine::listen_port() const {
    return impl_->session.listen_port();
}

std::string Engine::library_version() {
    return lt::version();
}

} // namespace torrent
