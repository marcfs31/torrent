#include "engine/engine.h"

#include <libtorrent/add_torrent_params.hpp>
#include <libtorrent/alert_types.hpp>
#include <libtorrent/fingerprint.hpp>
#include <libtorrent/hex.hpp>
#include <libtorrent/load_torrent.hpp>
#include <libtorrent/magnet_uri.hpp>
#include <libtorrent/peer_info.hpp>
#include <libtorrent/read_resume_data.hpp>
#include <libtorrent/session.hpp>
#include <libtorrent/session_params.hpp>
#include <libtorrent/settings_pack.hpp>
#include <libtorrent/torrent_handle.hpp>
#include <libtorrent/torrent_info.hpp>
#include <libtorrent/torrent_status.hpp>
#include <libtorrent/version.hpp>
#include <libtorrent/write_resume_data.hpp>

#include <openssl/crypto.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <ctime>
#include <deque>
#include <fstream>
#include <limits>
#include <map>
#include <sstream>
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

lt::add_torrent_params parse_file(const std::vector<char>& data) {
    lt::error_code error;
    auto params = lt::load_torrent_buffer(data, error, {});
    if (error) {
        throw EngineError("The .torrent file is not valid: " + error.message());
    }
    return params;
}

lt::add_torrent_params parse(const Engine::Source& from) {
    if (const auto* const data = std::get_if<std::vector<char>>(&from)) {
        return parse_file(*data);
    }
    const std::string& source = std::get<std::string>(from);
    lt::error_code error;
    if (starts_with_ignoring_case(source, "magnet:")) {
        auto params = lt::parse_magnet_uri(source, error);
        if (error) {
            throw EngineError("The magnet link is not valid: " + error.message());
        }
        return params;
    }
    return parse_file(read_torrent_file(source));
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

bool is_paused(const lt::torrent_status& status) {
    return bool(status.flags & lt::torrent_flags::paused);
}

State to_state(const lt::torrent_status& status) {
    if (status.errc) {
        return State::failed;
    }
    if (is_paused(status)) {
        return status.flags & lt::torrent_flags::auto_managed ? State::queued : State::paused;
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

Status to_status(const lt::torrent_status& from) {
    Status status;
    status.state = to_state(from);
    status.name = from.name;
    if (from.errc) {
        status.error = from.errc.message();
    }
    status.folder = from.save_path;
    status.finished = from.is_finished && from.has_metadata;
    status.done_bytes = from.total_wanted_done;
    status.total_bytes = from.total_wanted;
    status.downloaded_bytes = from.all_time_download;
    status.uploaded_bytes = from.all_time_upload;
    status.download_rate = from.download_payload_rate;
    status.upload_rate = from.upload_payload_rate;
    status.peers = from.num_peers;
    status.progress = from.progress_ppm / 1'000'000.0;
    status.added_at = from.added_time;
    status.seeding_seconds = from.seeding_duration.count();
    status.queue_position = static_cast<int>(from.queue_position);
    return status;
}

constexpr lt::status_flags_t status_fields =
    lt::torrent_handle::query_name | lt::torrent_handle::query_save_path;

constexpr lt::resume_data_flags_t save_fields =
    lt::torrent_handle::save_info_dict | lt::torrent_handle::flush_disk_cache;

lt::settings_pack make_settings(const EngineOptions& options) {
    lt::settings_pack settings;
    settings.set_str(lt::settings_pack::listen_interfaces, options.listen);
    settings.set_int(lt::settings_pack::download_rate_limit, options.download_limit);
    settings.set_int(lt::settings_pack::upload_rate_limit, options.upload_limit);
    for (const int setting : {lt::settings_pack::enable_dht, lt::settings_pack::enable_lsd,
                              lt::settings_pack::enable_upnp, lt::settings_pack::enable_natpmp}) {
        settings.set_bool(setting, options.discovery);
    }
    return settings;
}

// The OpenSSL inside this program would read the system's settings for OpenSSL. Those can hold
// options that only the system's own version knows, as on openSUSE, and then no session can start.
void ignore_system_openssl_settings() {
    OPENSSL_init_crypto(OPENSSL_INIT_NO_LOAD_CONFIG, nullptr);
}

lt::session_params make_params(const EngineOptions& options) {
    ignore_system_openssl_settings();
    lt::settings_pack settings = make_settings(options);
    settings.set_str(lt::settings_pack::user_agent, "ForsTorrent/" TORRENT_APP_VERSION);
    settings.set_str(lt::settings_pack::peer_fingerprint, lt::generate_fingerprint("TQ", 0, 2));
    settings.set_int(lt::settings_pack::alert_mask, lt::alert_category::error |
                                                        lt::alert_category::storage |
                                                        lt::alert_category::status);
    settings.set_int(lt::settings_pack::alert_queue_size, 100'000);
    // Every torrent runs at once until set_queue_limits().
    settings.set_int(lt::settings_pack::active_downloads, -1);
    settings.set_int(lt::settings_pack::active_seeds, -1);
    settings.set_int(lt::settings_pack::active_limit, std::numeric_limits<int>::max());
    return lt::session_params(settings);
}

Engine::Id make_id(const lt::info_hash_t& hashes) {
    return lt::aux::to_hex(hashes.has_v1() ? hashes.v1 : hashes.get_best());
}

std::vector<FileStatus> list_files(const lt::torrent_info& info) {
    std::vector<FileStatus> files;
    const lt::file_storage& layout = info.layout();
    for (const lt::file_index_t index : layout.file_range()) {
        if (layout.pad_file_at(index)) {
            continue; // only there to line up the next file
        }
        FileStatus file;
        file.index = static_cast<int>(index);
        file.path = layout.file_path(index);
#ifdef _WIN32
        std::replace(file.path.begin(), file.path.end(), '\\', '/');
#endif
        file.size = layout.file_size(index);
        files.push_back(std::move(file));
    }
    return files;
}

std::vector<lt::download_priority_t> make_priorities(const std::vector<int>& wanted,
                                                     const lt::torrent_info* info) {
    if (info == nullptr) {
        throw EngineError("The files of this torrent are not known yet.");
    }
    if (wanted.empty()) {
        throw EngineError("Choose at least one file.");
    }
    const lt::file_storage& layout = info->layout();
    std::vector<lt::download_priority_t> priorities(static_cast<std::size_t>(layout.num_files()),
                                                    lt::dont_download);
    for (const int index : wanted) {
        if (index < 0 || index >= layout.num_files() ||
            layout.pad_file_at(lt::file_index_t(index))) {
            throw EngineError("The torrent has no file number " + std::to_string(index) + ".");
        }
        priorities[static_cast<std::size_t>(index)] = lt::default_priority;
    }
    return priorities;
}

} // namespace

struct Engine::Impl {
    explicit Impl(const EngineOptions& options) : session(make_params(options)) {}

    struct Entry {
        lt::torrent_handle handle;
        // Why the app itself did not start the torrent, empty if it did.
        std::string problem;
    };

    struct Removal {
        Id id;
        std::vector<std::string> paths; // of the files to delete
    };

    [[nodiscard]] Entry& find(const Id& id) {
        const auto found = torrents.find(id);
        if (found == torrents.end()) {
            throw EngineError("There is no such torrent.");
        }
        return found->second;
    }

    [[nodiscard]] std::optional<Id> find_id(const lt::torrent_handle& handle) const {
        const auto found = ids.find(handle);
        return found == ids.end() ? std::nullopt : std::optional(found->second);
    }

    // The torrent in the list that shares a hash with this one. A link can hold only one of the
    // two hashes of a torrent, so comparing ids is not enough.
    [[nodiscard]] std::optional<Id> find_same(const lt::info_hash_t& hashes) const {
        for (const auto& [handle, id] : ids) {
            const lt::info_hash_t other = handle.info_hashes();
            if ((hashes.has_v1() && other.has_v1() && hashes.v1 == other.v1) ||
                (hashes.has_v2() && other.has_v2() && hashes.v2 == other.v2)) {
                return id;
            }
        }
        return std::nullopt;
    }

    [[nodiscard]] Status make_status(const Id& id, const lt::torrent_status& from) const {
        Status status = to_status(from);
        const auto found = torrents.find(id);
        if (found != torrents.end() && !found->second.problem.empty()) {
            status.state = State::failed;
            status.error = found->second.problem;
        }
        return status;
    }

    void insert(const Id& id, lt::torrent_handle handle, std::string problem = {}) {
        ids[handle] = id;
        torrents[id] = Entry{std::move(handle), std::move(problem)};
    }

    void request_save(const lt::torrent_handle& handle, lt::resume_data_flags_t flags) {
        handle.save_resume_data(flags);
        ++saving[handle];
    }

    void saved(const lt::torrent_handle& handle) {
        const auto found = saving.find(handle);
        if (found != saving.end() && --found->second == 0) {
            saving.erase(found);
        }
    }

    void finish_removal(const lt::torrent_handle& handle, const lt::error_code& error, Events& to) {
        const auto found = removing.find(handle);
        if (found == removing.end()) {
            return;
        }
        // libtorrent also reports a folder that it left because it holds other files, and it can
        // miss a file that it failed to delete. So this looks at what is really left.
        const auto& paths = found->second.paths;
        const bool left = std::any_of(paths.begin(), paths.end(), [](const std::string& path) {
            std::error_code ignored;
            return std::filesystem::is_regular_file(from_utf8(path), ignored);
        });
        std::string problem;
        if (left) {
            problem = error ? error.message() : "some files are still there";
        }
        to.removed.emplace_back(found->second.id, std::move(problem));
        removing.erase(found);
    }

    void remember(const Id& id, std::shared_ptr<const lt::torrent_info> info) {
        constexpr std::size_t most_kept = 8;
        std::erase_if(known_details, [&](const auto& known) { return known.first == id; });
        known_details.emplace_back(id, std::move(info));
        if (known_details.size() > most_kept) {
            known_details.pop_front();
        }
    }

    [[nodiscard]] std::shared_ptr<const lt::torrent_info> recall(const Id& id) const {
        for (const auto& [known, info] : known_details) {
            if (known == id) {
                return info;
            }
        }
        return nullptr;
    }

    lt::session session;
    std::map<Id, Entry> torrents;
    std::map<lt::torrent_handle, Id> ids;
    // Hidden torrents that only fetch the details of a magnet link.
    std::map<Id, lt::torrent_handle> previews;
    // Details from recent previews, so that adding the link does not fetch them again.
    std::deque<std::pair<Id, std::shared_ptr<const lt::torrent_info>>> known_details;
    std::map<lt::torrent_handle, Removal> removing;
    std::map<lt::torrent_handle, int> saving; // how many answers are still to come
    Events events;                            // that did not come from libtorrent
};

Engine::Engine(const EngineOptions& options) : impl_(std::make_unique<Impl>(options)) {}
Engine::~Engine() = default;

Engine::Id Engine::add(const Source& source, const AddOptions& options) {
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
    const Id id = make_id(params.info_hashes);
    if (impl_->find_same(params.info_hashes)) {
        throw EngineError("This torrent is already in the list.");
    }
    for (const auto& [handle, removal] : impl_->removing) {
        if (removal.id == id) {
            throw EngineError("The files of this torrent are still being deleted. Try again soon.");
        }
    }
    if (!params.ti) {
        params.ti = impl_->recall(id);
    }
    if (options.wanted_files) {
        params.file_priorities = make_priorities(*options.wanted_files, params.ti.get());
    }
    // libtorrent's queue starts and stops the torrents that are auto managed.
    params.flags &= ~(lt::torrent_flags::auto_managed | lt::torrent_flags::paused);
    params.flags |= options.paused ? lt::torrent_flags::paused : lt::torrent_flags::auto_managed;
    params.flags |= lt::torrent_flags::duplicate_is_error;
    params.added_time = std::time(nullptr);

    close_preview(id);
    // Stored right away, so that a crash a moment later does not lose the torrent.
    std::vector<char> data = lt::write_resume_data_buf(params);
    lt::error_code error;
    lt::torrent_handle handle = impl_->session.add_torrent(std::move(params), error);
    if (error) {
        throw EngineError("Could not add the torrent: " + error.message());
    }
    impl_->insert(id, std::move(handle));
    impl_->events.to_store.emplace_back(id, std::move(data));
    return id;
}

void Engine::load(const Id& id, const std::vector<char>& data) {
    lt::error_code error;
    lt::add_torrent_params params = lt::read_resume_data(data, error);
    if (error) {
        throw EngineError("The stored torrent is damaged: " + error.message());
    }
    params.flags |= lt::torrent_flags::duplicate_is_error;

    // On a drive that is not connected, starting would download everything again somewhere else.
    std::string problem;
    std::error_code folder_error;
    if (!std::filesystem::is_directory(from_utf8(params.save_path), folder_error)) {
        problem = "The download folder is missing. Connect its drive or create it, then resume.";
        params.flags &= ~lt::torrent_flags::auto_managed;
        params.flags |= lt::torrent_flags::paused;
    }
    lt::torrent_handle handle = impl_->session.add_torrent(std::move(params), error);
    if (error) {
        throw EngineError("Could not load the torrent: " + error.message());
    }
    impl_->insert(id, std::move(handle), std::move(problem));
}

Engine::Id Engine::open_preview(const Source& source, const std::vector<std::string>& peers) {
    lt::add_torrent_params params = parse(source);
    for (const std::string& peer : peers) {
        params.peers.push_back(parse_peer(peer));
    }
    if (const auto same = impl_->find_same(params.info_hashes)) {
        return *same;
    }
    const Id id = make_id(params.info_hashes);
    if (params.ti) {
        impl_->remember(id, params.ti);
    }
    if (impl_->recall(id) || impl_->previews.contains(id)) {
        return id;
    }
    // Nothing is wanted, so nothing should be written. The folder is a precaution.
    params.save_path = to_utf8(std::filesystem::temp_directory_path() / "torrent-preview");
    params.flags &= ~(lt::torrent_flags::auto_managed | lt::torrent_flags::paused);
    params.flags |= lt::torrent_flags::default_dont_download | lt::torrent_flags::upload_mode |
                    lt::torrent_flags::duplicate_is_error;
    lt::error_code error;
    lt::torrent_handle handle = impl_->session.add_torrent(std::move(params), error);
    if (error) {
        throw EngineError("Could not open the magnet link: " + error.message());
    }
    impl_->previews.emplace(id, std::move(handle));
    return id;
}

std::optional<Engine::Contents> Engine::preview_contents(const Id& id) const {
    std::shared_ptr<const lt::torrent_info> info = impl_->recall(id);
    if (!info && impl_->torrents.contains(id)) {
        info = impl_->find(id).handle.torrent_file();
    }
    if (!info) {
        return std::nullopt;
    }
    return Contents{id, info->name(), list_files(*info)};
}

void Engine::close_preview(const Id& id) {
    const auto found = impl_->previews.find(id);
    if (found != impl_->previews.end()) {
        impl_->session.remove_torrent(found->second);
        impl_->previews.erase(found);
    }
}

bool Engine::contains(const Id& id) const {
    return impl_->torrents.contains(id);
}

Status Engine::status(const Id& id) const {
    return impl_->make_status(id, impl_->find(id).handle.status(status_fields));
}

std::vector<std::pair<Engine::Id, Status>> Engine::statuses() const {
    std::vector<std::pair<Id, Status>> result;
    const auto all = impl_->session.get_torrent_status(
        [](const lt::torrent_status&) { return true; }, status_fields);
    for (const lt::torrent_status& status : all) {
        if (const auto id = impl_->find_id(status.handle)) {
            result.emplace_back(*id, impl_->make_status(*id, status));
        }
    }
    return result;
}

void Engine::pause(const Id& id) {
    const Impl::Entry& entry = impl_->find(id);
    entry.handle.unset_flags(lt::torrent_flags::auto_managed);
    entry.handle.pause();
    impl_->request_save(entry.handle, save_fields);
}

void Engine::resume(const Id& id) {
    Impl::Entry& entry = impl_->find(id);
    if (!entry.problem.empty()) {
        std::error_code error;
        const auto folder =
            from_utf8(entry.handle.status(lt::torrent_handle::query_save_path).save_path);
        if (!std::filesystem::is_directory(folder, error)) {
            throw EngineError(entry.problem);
        }
        entry.problem.clear();
        // The missing files may have been checked while the folder was gone.
        entry.handle.force_recheck();
    }
    entry.handle.clear_error();
    // The queue decides when it starts. Without limits that is at once.
    entry.handle.set_flags(lt::torrent_flags::auto_managed);
    impl_->request_save(entry.handle, save_fields);
}

void Engine::set_queue_limits(const QueueLimits& limits) {
    const auto or_unlimited = [](int limit) { return limit == 0 ? -1 : limit; };
    lt::settings_pack settings;
    settings.set_int(lt::settings_pack::active_downloads, or_unlimited(limits.downloads));
    settings.set_int(lt::settings_pack::active_seeds, or_unlimited(limits.seeds));
    impl_->session.apply_settings(std::move(settings));
}

void Engine::move_in_queue(const Id& id, int position) {
    impl_->find(id).handle.queue_position_set(lt::queue_position_t(std::max(position, 0)));
}

void Engine::set_speed_limits(const Id& id, const SpeedLimits& limits) {
    const lt::torrent_handle& handle = impl_->find(id).handle;
    handle.set_download_limit(limits.download);
    handle.set_upload_limit(limits.upload);
    impl_->request_save(handle, save_fields);
}

SpeedLimits Engine::speed_limits(const Id& id) const {
    const lt::torrent_handle& handle = impl_->find(id).handle;
    return {std::max(handle.download_limit(), 0), std::max(handle.upload_limit(), 0)};
}

void Engine::set_speed_limits(const SpeedLimits& limits) {
    lt::settings_pack settings;
    settings.set_int(lt::settings_pack::download_rate_limit, limits.download);
    settings.set_int(lt::settings_pack::upload_rate_limit, limits.upload);
    impl_->session.apply_settings(std::move(settings));
}

void Engine::set_all_paused(bool paused) {
    if (paused) {
        impl_->session.pause();
    } else {
        impl_->session.resume();
    }
}

void Engine::remove(const Id& id, bool delete_files) {
    const lt::torrent_handle handle = impl_->find(id).handle;
    if (delete_files) {
        impl_->removing.emplace(handle, Impl::Removal{id, file_paths(id)});
    }
    impl_->ids.erase(handle);
    impl_->torrents.erase(id);
    impl_->saving.erase(handle);
    if (delete_files) {
        impl_->session.remove_torrent(handle, lt::session::delete_files);
    } else {
        impl_->session.remove_torrent(handle, lt::session::delete_partfile);
        impl_->events.removed.emplace_back(id, "");
    }
}

std::vector<FileStatus> Engine::files(const Id& id) const {
    const lt::torrent_handle& handle = impl_->find(id).handle;
    const auto info = handle.torrent_file();
    if (!info) {
        return {};
    }
    std::vector<FileStatus> files = list_files(*info);
    const std::vector<std::int64_t> done = handle.file_progress();
    const std::vector<lt::download_priority_t> priorities = handle.get_file_priorities();
    for (FileStatus& file : files) {
        const auto index = static_cast<std::size_t>(file.index);
        if (index < done.size()) {
            file.done_bytes = done[index];
        }
        file.wanted = index >= priorities.size() || priorities[index] != lt::dont_download;
    }
    return files;
}

void Engine::set_wanted_files(const Id& id, const std::vector<int>& indexes) {
    const lt::torrent_handle& handle = impl_->find(id).handle;
    handle.prioritize_files(make_priorities(indexes, handle.torrent_file().get()));
    impl_->request_save(handle, save_fields);
}

std::vector<PeerStatus> Engine::peers(const Id& id) const {
    std::vector<lt::peer_info> from;
    impl_->find(id).handle.get_peer_info(from);
    std::vector<PeerStatus> peers;
    for (const lt::peer_info& info : from) {
        if (info.flags & (lt::peer_info::connecting | lt::peer_info::handshake)) {
            continue;
        }
        std::ostringstream address;
        address << info.remote_endpoint();
        peers.push_back({address.str(), info.client, info.progress_ppm / 1'000'000.0,
                         info.payload_down_speed, info.payload_up_speed});
    }
    return peers;
}

std::vector<std::string> Engine::file_paths(const Id& id) const {
    const lt::torrent_status from = impl_->find(id).handle.status(
        lt::torrent_handle::query_torrent_file | lt::torrent_handle::query_save_path);
    std::vector<std::string> paths;
    if (const auto info = from.torrent_file.lock()) {
        for (const lt::file_index_t file : info->layout().file_range()) {
            paths.push_back(info->layout().file_path(file, from.save_path));
        }
    }
    return paths;
}

void Engine::refresh() {
    impl_->session.post_torrent_updates(status_fields);
}

Engine::Events Engine::poll() {
    std::vector<lt::alert*> alerts;
    impl_->session.pop_alerts(&alerts);
    Events events = std::exchange(impl_->events, {});

    for (lt::alert* const alert : alerts) {
        if (const auto* update = lt::alert_cast<lt::state_update_alert>(alert)) {
            for (const lt::torrent_status& status : update->status) {
                if (const auto id = impl_->find_id(status.handle)) {
                    events.changed.emplace_back(*id, impl_->make_status(*id, status));
                }
            }
        } else if (const auto* saved = lt::alert_cast<lt::save_resume_data_alert>(alert)) {
            impl_->saved(saved->handle);
            if (const auto id = impl_->find_id(saved->handle)) {
                events.to_store.emplace_back(*id, lt::write_resume_data_buf(saved->params));
            }
        } else if (const auto* unsaved = lt::alert_cast<lt::save_resume_data_failed_alert>(alert)) {
            impl_->saved(unsaved->handle); // nothing changed, or it was just removed
        } else if (const auto* received = lt::alert_cast<lt::metadata_received_alert>(alert)) {
            if (const auto id = impl_->find_id(received->handle)) {
                events.got_details.push_back(*id);
                impl_->request_save(received->handle, save_fields);
                continue;
            }
            for (const auto& [id, handle] : impl_->previews) {
                if (handle == received->handle) {
                    if (auto info = handle.torrent_file()) {
                        const Id found = id; // close_preview() removes the original
                        impl_->remember(found, std::move(info));
                        events.got_details.push_back(found);
                        close_preview(found);
                    }
                    break;
                }
            }
        } else if (const auto* finished = lt::alert_cast<lt::torrent_finished_alert>(alert)) {
            if (impl_->find_id(finished->handle)) {
                // Otherwise the last parts stay in memory until there is more to write.
                finished->handle.flush_cache();
                impl_->request_save(finished->handle,
                                    save_fields | lt::torrent_handle::only_if_modified);
            }
        } else if (const auto* deleted = lt::alert_cast<lt::torrent_deleted_alert>(alert)) {
            impl_->finish_removal(deleted->handle, {}, events);
        } else if (const auto* kept = lt::alert_cast<lt::torrent_delete_failed_alert>(alert)) {
            impl_->finish_removal(kept->handle, kept->error, events);
        }
    }
    return events;
}

void Engine::set_notify(const std::function<void()>& notify) {
    impl_->session.set_alert_notify(notify);
}

void Engine::save_changed() {
    for (const auto& [id, entry] : impl_->torrents) {
        impl_->request_save(entry.handle, save_fields | lt::torrent_handle::only_if_modified);
    }
}

bool Engine::is_saving() const {
    return !impl_->saving.empty();
}

void Engine::set_options(const EngineOptions& options) {
    impl_->session.apply_settings(make_settings(options));
}

bool Engine::flush(const Id& id, std::chrono::milliseconds timeout) {
    const lt::torrent_handle& handle = impl_->find(id).handle;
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

void Engine::recheck(const Id& id) {
    impl_->find(id).handle.force_recheck();
}

int Engine::listen_port() const {
    return impl_->session.listen_port();
}

std::string Engine::library_version() {
    return lt::version();
}

} // namespace torrent
