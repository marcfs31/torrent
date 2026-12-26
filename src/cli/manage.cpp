#include "cli/manage.h"

#include "cli/common.h"
#include "cli/connection.h"
#include "cli/terminal.h"
#include "engine/text.h"
#include "protocol/json.h"

#include <CLI/CLI.hpp>

#include <QDir>
#include <QEventLoop>
#include <QJsonDocument>
#include <QMap>

#include <algorithm>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <tuple>

namespace torrent::cli {

namespace {

using api::Torrent;

std::string percent(double progress) {
    return std::to_string(static_cast<int>(progress * 100)) + "%";
}

std::string speed(int rate) {
    return rate > 0 ? format_bytes(rate) + "/s" : "-";
}

std::string describe(const Torrent& torrent) {
    switch (torrent.state) {
    case api::State::fetching_details:
        return "details";
    case api::State::checking:
        return "checking";
    case api::State::queued:
        return "queued";
    case api::State::downloading:
        return "downloading";
    case api::State::seeding:
        return "seeding";
    case api::State::paused:
        return torrent.finished ? "done, paused" : "paused";
    case api::State::failed:
        break;
    }
    return "failed";
}

const std::vector<int> list_widths{short_id, 12, 5, 10, 12, 12, 5};

void write_list(std::ostream& out, const QList<Torrent>& torrents) {
    write_row(out, {"ID", "STATE", "DONE", "SIZE", "DOWN", "UP", "PEERS", "NAME"}, list_widths);
    for (const Torrent& torrent : torrents) {
        write_row(out,
                  {torrent.id.left(short_id).toStdString(), describe(torrent),
                   percent(torrent.progress), format_bytes(torrent.total_bytes),
                   speed(torrent.download_rate), speed(torrent.upload_rate),
                   std::to_string(torrent.peers), name_of(torrent)},
                  list_widths);
    }
}

void write_files(std::ostream& out, const QList<api::File>& files, bool with_progress) {
    const std::vector<int> widths =
        with_progress ? std::vector<int>{5, 5, 6, 10} : std::vector<int>{5, 10};
    write_row(out,
              with_progress ? std::vector<std::string>{"FILE", "GET", "DONE", "SIZE", "PATH"}
                            : std::vector<std::string>{"FILE", "SIZE", "PATH"},
              widths);
    for (const api::File& file : files) {
        std::vector<std::string> cells{std::to_string(file.index)};
        if (with_progress) {
            const double done = file.size > 0 ? static_cast<double>(file.done_bytes) /
                                                    static_cast<double>(file.size)
                                              : 1;
            cells.emplace_back(file.wanted ? "yes" : "no");
            cells.push_back(percent(done));
        }
        cells.push_back(format_bytes(file.size));
        cells.push_back(safe(file.path));
        write_row(out, cells, widths);
    }
}

struct Choice {
    std::vector<std::string> ids;
    bool all = false;
};

void add_choice(CLI::App& command, Choice& choice) {
    CLI::Option* const ids =
        command.add_option("id", choice.ids, "Start of the id, as shown by \"torrent list\"");
    CLI::Option* const all = command.add_flag("--all", choice.all, "Every torrent in the list");
    ids->excludes(all);
}

QList<Torrent> choose(Connection& connection, const Choice& choice) {
    if (!choice.all && choice.ids.empty()) {
        throw std::runtime_error("Name at least one torrent, or use --all.");
    }
    QList<Torrent> torrents = list_all(connection);
    if (choice.all) {
        return torrents;
    }
    QList<Torrent> chosen;
    for (const std::string& id : choice.ids) {
        Torrent torrent = find_one(torrents, id);
        if (!chosen.contains(torrent)) {
            chosen.append(torrent);
        }
    }
    return chosen;
}

// The service runs in another folder, so it needs full paths.
QString full_source(const std::string& source) {
    QString text = QString::fromStdString(source);
    for (const char* const link : {"magnet:", "http://", "https://"}) {
        if (text.startsWith(QLatin1String(link), Qt::CaseInsensitive)) {
            return text;
        }
    }
    return QDir::cleanPath(QDir::current().absoluteFilePath(QDir::fromNativeSeparators(text)));
}

QString full_folder(const std::string& folder) {
    return folder.empty() ? QString() : full_source(folder);
}

QStringList to_qt(const std::vector<std::string>& list) {
    QStringList result;
    for (const std::string& item : list) {
        result.append(QString::fromStdString(item));
    }
    return result;
}

api::Preview look_inside(Connection& connection, const QString& source, const QStringList& peers) {
    if (use_terminal(Stream::error) && source.startsWith("magnet:", Qt::CaseInsensitive)) {
        std::cerr << "Looking for peers that have the details. Press Ctrl+C to stop.\n";
    }
    return connection.wait<api::Preview>([&](auto reply) {
        connection.client().preview(source, peers, &connection.client(), reply);
    });
}

struct AddArguments {
    std::vector<std::string> sources;
    std::string folder;
    std::string files;
    std::vector<std::string> peers;
    bool paused = false;
};

int add(const AddArguments& arguments) {
    api::AddRequest request;
    request.folder = full_folder(arguments.folder);
    request.paused = arguments.paused;
    request.peers = to_qt(arguments.peers);
    if (!arguments.files.empty()) {
        if (arguments.sources.size() > 1) {
            throw std::runtime_error("--files works with one torrent at a time.");
        }
        const std::vector<int> indexes = parse_indexes(arguments.files);
        request.wanted_files.emplace(indexes.cbegin(), indexes.cend());
    }
    Connection connection;
    int code = 0;
    for (const std::string& source : arguments.sources) {
        request.source = full_source(source);
        try {
            if (request.wanted_files) {
                look_inside(connection, request.source, request.peers); // so its files are known
            }
            const auto torrent = connection.wait<Torrent>(
                [&](auto reply) { connection.client().add(request, &connection.client(), reply); });
            std::cout << "Added " << name_of(torrent) << " ("
                      << torrent.id.left(short_id).toStdString() << ")\n";
        } catch (const std::runtime_error& error) {
            // The others may still work.
            std::cerr << printable(source) << ": " << printable(error.what()) << '\n';
            code = 1;
        }
    }
    return code;
}

int list(bool json) {
    Connection connection;
    const QList<Torrent> torrents = list_all(connection);
    if (json) {
        print_json(QJsonDocument(api::list_to_json(torrents)));
    } else if (torrents.isEmpty()) {
        std::cout << "No torrents yet. Add one with \"torrent add\".\n";
    } else {
        write_list(std::cout, torrents);
    }
    if (!json) {
        const auto status = connection.wait<api::RulesStatus>(
            [&](auto reply) { connection.client().rules_status(&connection.client(), reply); });
        if (status.paused) {
            std::cout << "The schedule has paused all transfers.\n";
        }
        if (!status.watched_folder_problem.isEmpty()) {
            std::cout << "Watched folder: " << safe(status.watched_folder_problem) << '\n';
        }
    }
    return 0;
}

int show(const std::string& id, bool json) {
    Connection connection;
    const Torrent torrent = find_one(list_all(connection), id);
    if (json) {
        print_json(QJsonDocument(api::to_json(torrent)));
        return 0;
    }
    std::ostringstream ratio;
    ratio << std::fixed << std::setprecision(2) << torrent.ratio;
    const std::vector<int> widths{9};
    write_row(std::cout, {"Name", name_of(torrent)}, widths);
    write_row(std::cout, {"ID", torrent.id.toStdString()}, widths);
    write_row(std::cout, {"State", describe(torrent)}, widths);
    if (!torrent.error.isEmpty()) {
        write_row(std::cout, {"Problem", safe(torrent.error)}, widths);
    }
    write_row(std::cout, {"Folder", safe(QDir::toNativeSeparators(torrent.folder))}, widths);
    write_row(std::cout,
              {"Done", percent(torrent.progress) + ", " + format_bytes(torrent.done_bytes) +
                           " of " + format_bytes(torrent.total_bytes)},
              widths);
    write_row(std::cout,
              {"Uploaded", format_bytes(torrent.uploaded_bytes) + ", ratio " + ratio.str()},
              widths);
    write_row(
        std::cout,
        {"Speed", speed(torrent.download_rate) + " down, " + speed(torrent.upload_rate) + " up"},
        widths);
    write_row(std::cout, {"Peers", std::to_string(torrent.peers)}, widths);
    return 0;
}

struct FilesArguments {
    std::string id;
    std::string only;
    bool all = false;
    bool json = false;
};

int files(const FilesArguments& arguments) {
    std::vector<int> wanted;
    if (!arguments.only.empty()) {
        wanted = parse_indexes(arguments.only);
    }
    Connection connection;
    const QString id = find_one(list_all(connection), arguments.id).id;
    const auto read = [&] {
        return connection.wait<QList<api::File>>(
            [&](auto reply) { connection.client().files(id, &connection.client(), reply); });
    };
    QList<api::File> files = read();
    if (arguments.all) {
        for (const api::File& file : std::as_const(files)) {
            wanted.push_back(file.index);
        }
    }
    if (arguments.all || !arguments.only.empty()) {
        connection.wait<api::Done>([&](auto reply) {
            connection.client().set_wanted_files(id, {wanted.cbegin(), wanted.cend()},
                                                 &connection.client(), reply);
        });
        files = read();
    }
    if (arguments.json) {
        print_json(QJsonDocument(api::list_to_json(files)));
    } else if (files.isEmpty()) {
        std::cout << "The files are not known yet.\n";
    } else {
        write_files(std::cout, files, true);
    }
    return 0;
}

int peers(const std::string& id, bool json) {
    Connection connection;
    const QString full_id = find_one(list_all(connection), id).id;
    const auto peers = connection.wait<QList<api::Peer>>(
        [&](auto reply) { connection.client().peers(full_id, &connection.client(), reply); });
    if (json) {
        print_json(QJsonDocument(api::list_to_json(peers)));
    } else if (peers.isEmpty()) {
        std::cout << "No peers.\n";
    } else {
        const std::vector<int> widths{45, 5, 12, 12};
        write_row(std::cout, {"ADDRESS", "DONE", "DOWN", "UP", "PROGRAM"}, widths);
        for (const api::Peer& peer : peers) {
            write_row(std::cout,
                      {safe(peer.address), percent(peer.progress), speed(peer.download_rate),
                       speed(peer.upload_rate), safe(peer.client)},
                      widths);
        }
    }
    return 0;
}

int inspect(const std::string& source, const std::vector<std::string>& peers, bool json) {
    Connection connection;
    const auto preview = look_inside(connection, full_source(source), to_qt(peers));
    if (json) {
        print_json(QJsonDocument(api::to_json(preview)));
        return 0;
    }
    std::cout << safe(preview.name) << ", " << format_bytes(preview.total_bytes)
              << (preview.already_added ? ", already in the list" : "") << '\n';
    write_files(std::cout, preview.files, false);
    return 0;
}

using ChangeMany = Client::RequestId (Client::*)(const QStringList&, QObject*,
                                                 Client::Reply<api::Done>);

// Runs `change` on the chosen torrents and prints what happened to each.
template <class Change>
int change(const Choice& choice, const std::string& done, const Change& change) {
    Connection connection;
    const QList<Torrent> torrents = choose(connection, choice);
    if (torrents.isEmpty()) {
        std::cout << "The list is empty.\n";
        return 0;
    }
    QStringList ids;
    for (const Torrent& torrent : torrents) {
        ids.append(torrent.id);
    }
    connection.wait<api::Done>([&](auto reply) { change(connection.client(), ids, reply); });
    for (const Torrent& torrent : torrents) {
        std::cout << done << ' ' << name_of(torrent) << '\n';
    }
    return 0;
}

int watch() {
    if (!use_terminal(Stream::output)) {
        throw std::runtime_error(
            "\"torrent watch\" needs a terminal. Use \"torrent list --json\" in scripts.");
    }
    Connection connection;
    Client& client = connection.client();
    QEventLoop loop;
    QMap<QString, Torrent> torrents;
    QString problem;

    const auto draw = [&] {
        QList<Torrent> shown = newest_last(torrents.values());
        const int room = std::max(terminal_height() - 4, 1);
        const auto hidden = std::max<qsizetype>(shown.size() - room, 0);
        shown = shown.first(shown.size() - hidden);
        std::ostringstream out;
        out << "\x1b[H\x1b[J"; // draws over the last one
        write_list(out, shown);
        if (hidden > 0) {
            out << "and " << hidden << " more\n";
        }
        out << "Press Ctrl+C to stop watching. The downloads continue.\n";
        std::cout << out.str() << std::flush;
    };
    QObject::connect(&client, &Client::torrents_reset, &loop, [&](const QList<Torrent>& all) {
        torrents.clear();
        for (const Torrent& torrent : all) {
            torrents.insert(torrent.id, torrent);
        }
        draw();
    });
    QObject::connect(&client, &Client::torrents_changed, &loop, [&](const QList<Torrent>& some) {
        for (const Torrent& torrent : some) {
            torrents.insert(torrent.id, torrent);
        }
        draw();
    });
    QObject::connect(&client, &Client::torrents_removed, &loop, [&](const QStringList& ids) {
        for (const QString& id : ids) {
            torrents.remove(id);
        }
        draw();
    });
    QObject::connect(&client, &Client::disconnected, &loop, [&](const api::Error& reason) {
        problem = reason.message;
        loop.quit();
    });
    client.subscribe();
    loop.exec();
    throw std::runtime_error(problem.toStdString());
}

struct SettingsArguments {
    std::string folder;
    std::string download_limit;
    std::string upload_limit;
    std::optional<int> port;
    std::string discovery;
    std::optional<int> max_downloads;
    std::optional<int> max_seeds;
    std::string seed_ratio;
    std::string seed_time;
    std::string watched_folder;
    bool json = false;
};

int settings(const SettingsArguments& arguments) {
    Connection connection;
    auto settings = connection.wait<api::Settings>(
        [&](auto reply) { connection.client().settings(&connection.client(), reply); });
    const api::Settings before = settings;
    if (!arguments.folder.empty()) {
        settings.download_folder = full_folder(arguments.folder);
    }
    if (!arguments.download_limit.empty()) {
        settings.download_limit = parse_speed(arguments.download_limit);
    }
    if (!arguments.upload_limit.empty()) {
        settings.upload_limit = parse_speed(arguments.upload_limit);
    }
    if (arguments.port) {
        settings.listen_port = *arguments.port;
    }
    if (!arguments.discovery.empty()) {
        settings.discovery = arguments.discovery == "on";
    }
    if (arguments.max_downloads) {
        settings.max_active_downloads = *arguments.max_downloads;
    }
    if (arguments.max_seeds) {
        settings.max_active_seeds = *arguments.max_seeds;
    }
    if (!arguments.seed_ratio.empty()) {
        settings.seeding.ratio = parse_ratio(arguments.seed_ratio);
    }
    if (!arguments.seed_time.empty()) {
        settings.seeding.minutes = parse_minutes(arguments.seed_time);
    }
    if (!arguments.watched_folder.empty()) {
        settings.watched_folder =
            arguments.watched_folder == "none" ? QString() : full_folder(arguments.watched_folder);
    }
    if (settings != before) {
        settings = connection.wait<api::Settings>([&](auto reply) {
            connection.client().set_settings(settings, &connection.client(), reply);
        });
    }
    if (arguments.json) {
        print_json(QJsonDocument(api::to_json(settings)));
        return 0;
    }
    const std::vector<int> widths{14};
    write_row(std::cout, {"folder", safe(QDir::toNativeSeparators(settings.download_folder))},
              widths);
    write_row(std::cout, {"download-limit", limit(settings.download_limit)}, widths);
    write_row(std::cout, {"upload-limit", limit(settings.upload_limit)}, widths);
    write_row(std::cout,
              {"port", settings.listen_port == 0 ? "any" : std::to_string(settings.listen_port)},
              widths);
    write_row(std::cout, {"discovery", settings.discovery ? "on" : "off"}, widths);
    const auto count = [](int most) { return most == 0 ? "no limit" : std::to_string(most); };
    write_row(std::cout, {"max-downloads", count(settings.max_active_downloads)}, widths);
    write_row(std::cout, {"max-seeds", count(settings.max_active_seeds)}, widths);
    write_row(std::cout, {"seed-ratio", ratio_limit(settings.seeding.ratio)}, widths);
    write_row(std::cout, {"seed-time", time_limit(settings.seeding.minutes)}, widths);
    write_row(std::cout,
              {"watch-folder", settings.watched_folder.isEmpty()
                                   ? "none"
                                   : safe(QDir::toNativeSeparators(settings.watched_folder))},
              widths);
    if (!settings.schedule.isEmpty()) {
        std::cout << "The schedule can replace the speed limits. See \"torrent schedule\".\n";
    }
    return 0;
}

int service_start() {
    Connection connection;
    std::cout << "The background service is running (version "
              << safe(connection.client().service().version) << ").\n";
    return 0;
}

// These two leave a service that is not running alone.
int service_status() {
    Client client({.start_service = false, .data_folder = {}}, nullptr);
    if (!Connection::try_open(client)) {
        std::cout << "The background service is not running.\n";
        return 1;
    }
    std::cout << "The background service is running (version " << safe(client.service().version)
              << ", process " << client.service().pid << ").\n";
    return 0;
}

int service_stop() {
    Client client({.start_service = false, .data_folder = {}}, nullptr);
    if (!Connection::try_open(client)) {
        std::cout << "The background service is not running.\n";
        return 0;
    }
    QEventLoop loop;
    bool stopped = false;
    // It answers once everything is saved. Losing the connection means that it is gone as well.
    client.shut_down(&client, [&](const api::Result<api::Done>&) {
        stopped = true;
        loop.quit();
    });
    if (!stopped) {
        loop.exec();
    }
    std::cout << "Stopped the background service.\n";
    return 0;
}

} // namespace

void add_manage_commands(CLI::App& app, std::function<int()>& action) {
    const char* const group = "Background downloads";
    const auto command = [&](const char* name, const char* description) {
        CLI::App* const added = app.add_subcommand(name, description);
        added->group(group);
        return added;
    };
    const auto id_option = [](CLI::App* to, std::string& id) {
        to->add_option("id", id, "Start of the id, as shown by \"torrent list\"")->required();
    };
    const auto json_flag = [](CLI::App* to, bool& json) {
        to->add_flag("--json", json, "Print JSON for scripts");
    };
    const auto peer_option = [](CLI::App* to, std::vector<std::string>& peers) {
        to->add_option("--peer", peers, "Also connect to this peer (address:port)")
            ->allow_extra_args(false);
    };

    {
        CLI::App* const to = command("add", "Add torrents and download them in the background");
        const auto arguments = std::make_shared<AddArguments>();
        to->add_option("source", arguments->sources, "Magnet links or .torrent files")->required();
        to->add_option("-o,--output", arguments->folder,
                       "Folder to save to, instead of the one in the settings");
        to->add_option("--files", arguments->files,
                       "Download only these files, such as 0,2-4. See \"torrent inspect\"");
        to->add_flag("--paused", arguments->paused, "Do not start yet");
        peer_option(to, arguments->peers);
        to->callback([&action, arguments] { action = [arguments] { return add(*arguments); }; });
    }
    {
        CLI::App* const to = command("inspect", "Show what a torrent holds without adding it");
        const auto source = std::make_shared<std::string>();
        const auto peers = std::make_shared<std::vector<std::string>>();
        const auto json = std::make_shared<bool>();
        to->add_option("source", *source, "Magnet link or .torrent file")->required();
        peer_option(to, *peers);
        json_flag(to, *json);
        to->callback([&action, source, peers, json] {
            action = [source, peers, json] { return inspect(*source, *peers, *json); };
        });
    }
    {
        CLI::App* const to = command("list", "Show all torrents");
        const auto json = std::make_shared<bool>();
        json_flag(to, *json);
        to->callback([&action, json] { action = [json] { return list(*json); }; });
    }
    command("watch", "Show all torrents and keep the list up to date")->callback([&action] {
        action = watch;
    });
    {
        CLI::App* const to = command("show", "Show one torrent in detail");
        const auto id = std::make_shared<std::string>();
        const auto json = std::make_shared<bool>();
        id_option(to, *id);
        json_flag(to, *json);
        to->callback([&action, id, json] { action = [id, json] { return show(*id, *json); }; });
    }
    {
        CLI::App* const to = command("files", "Show the files of a torrent, or choose among them");
        const auto arguments = std::make_shared<FilesArguments>();
        id_option(to, arguments->id);
        CLI::Option* const only =
            to->add_option("--only", arguments->only, "Download only these files, such as 0,2-4");
        CLI::Option* const all = to->add_flag("--all", arguments->all, "Download every file");
        only->excludes(all);
        json_flag(to, arguments->json);
        to->callback([&action, arguments] { action = [arguments] { return files(*arguments); }; });
    }
    {
        CLI::App* const to = command("peers", "Show the peers of a torrent");
        const auto id = std::make_shared<std::string>();
        const auto json = std::make_shared<bool>();
        id_option(to, *id);
        json_flag(to, *json);
        to->callback([&action, id, json] { action = [id, json] { return peers(*id, *json); }; });
    }

    const auto simple = [&](const char* name, const char* description, const char* done,
                            ChangeMany request) {
        CLI::App* const to = command(name, description);
        const auto choice = std::make_shared<Choice>();
        add_choice(*to, *choice);
        to->callback([&action, choice, done, request] {
            action = [choice, done, request] {
                return change(*choice, done,
                              [request](Client& client, const QStringList& ids, const auto& reply) {
                                  (client.*request)(ids, &client, reply);
                              });
            };
        });
    };
    simple("pause", "Pause torrents", "Paused", &Client::pause);
    simple("resume", "Resume torrents, or retry failed ones", "Resumed", &Client::resume);
    simple("recheck", "Check the files on disk again", "Checking", &Client::recheck);
    {
        CLI::App* const to = command("remove", "Remove torrents from the list");
        const auto choice = std::make_shared<Choice>();
        const auto delete_files = std::make_shared<bool>();
        add_choice(*to, *choice);
        to->add_flag("--delete-files", *delete_files,
                     "Also delete the downloaded files. This cannot be undone");
        to->callback([&action, choice, delete_files] {
            action = [choice, delete_files] {
                return change(*choice, *delete_files ? "Removed and deleted" : "Removed",
                              [&](Client& client, const QStringList& ids, const auto& reply) {
                                  client.remove(ids, *delete_files, &client, reply);
                              });
            };
        });
    }
    {
        CLI::App* const to = command("settings", "Show or change the settings");
        const auto arguments = std::make_shared<SettingsArguments>();
        to->add_option("--folder", arguments->folder, "Where new torrents are saved");
        to->add_option("--download-limit", arguments->download_limit,
                       "Bytes per second for all torrents together, such as 500K, 1.5M or none");
        to->add_option("--upload-limit", arguments->upload_limit,
                       "Bytes per second for all torrents together, such as 500K, 1.5M or none");
        to->add_option("--port", arguments->port, "Port for other peers, or 0 for any")
            ->check(CLI::Range(0, 65535));
        to->add_option("--discovery", arguments->discovery,
                       "Whether to find peers without a tracker")
            ->check(CLI::IsMember({"on", "off"}));
        to->add_option("--max-downloads", arguments->max_downloads,
                       "How many downloads run at once, or 0 for no limit")
            ->check(CLI::NonNegativeNumber);
        to->add_option("--max-seeds", arguments->max_seeds,
                       "How many finished torrents seed at once, or 0 for no limit")
            ->check(CLI::NonNegativeNumber);
        to->add_option(
            "--seed-ratio", arguments->seed_ratio,
            "Stop seeding after uploading this many times the size, such as 1.5 or none");
        to->add_option("--seed-time", arguments->seed_time,
                       "Stop seeding after this long, such as 90m, 12h, 2d or none");
        to->add_option("--watch-folder", arguments->watched_folder,
                       "Add the .torrent files that are put into this folder, or none");
        json_flag(to, arguments->json);
        to->callback(
            [&action, arguments] { action = [arguments] { return settings(*arguments); }; });
    }
    {
        CLI::App* const to =
            command("service", "Start, stop or check the background service. Other commands "
                               "start it when they need it");
        to->require_subcommand(1);
        to->add_subcommand("start", "Start it")->callback([&action] { action = service_start; });
        to->add_subcommand("stop", "Save everything and stop it")->callback([&action] {
            action = service_stop;
        });
        to->add_subcommand("status", "Say whether it is running")->callback([&action] {
            action = service_status;
        });
    }
}

} // namespace torrent::cli
