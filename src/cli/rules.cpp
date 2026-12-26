#include "cli/common.h"
#include "cli/connection.h"
#include "cli/manage.h"
#include "protocol/json.h"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>

namespace torrent::cli {

namespace {

using api::Torrent;

QList<Torrent> in_queue(QList<Torrent> torrents) {
    torrents.removeIf([](const Torrent& torrent) { return torrent.queue_position < 0; });
    std::sort(torrents.begin(), torrents.end(), [](const Torrent& a, const Torrent& b) {
        return a.queue_position < b.queue_position;
    });
    return torrents;
}

std::string queue_state(const Torrent& torrent) {
    switch (torrent.state) {
    case api::State::queued:
        return "waiting";
    case api::State::paused:
        return "paused";
    case api::State::failed:
        return "failed";
    default:
        return "active";
    }
}

int show_queue(bool json) {
    Connection connection;
    const QList<Torrent> queue = in_queue(list_all(connection));
    if (json) {
        print_json(QJsonDocument(api::list_to_json(queue)));
        return 0;
    }
    if (queue.isEmpty()) {
        std::cout << "Nothing is left to download.\n";
        return 0;
    }
    const std::vector<int> widths{5, short_id, 7};
    write_row(std::cout, {"PLACE", "ID", "STATE", "NAME"}, widths);
    for (const Torrent& torrent : queue) {
        write_row(std::cout,
                  {std::to_string(torrent.queue_position + 1),
                   torrent.id.left(short_id).toStdString(), queue_state(torrent), name_of(torrent)},
                  widths);
    }
    return 0;
}

// People count from 1, the service from 0.
int parse_place(const std::string& text, int now, int last) {
    if (text == "top") {
        return 0;
    }
    if (text == "up") {
        return std::max(now - 1, 0);
    }
    if (text == "down") {
        return std::min(now + 1, last);
    }
    if (text == "bottom") {
        return last;
    }
    int place = 0;
    const char* const end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, place);
    if (result.ec != std::errc() || result.ptr != end || place < 1) {
        throw std::invalid_argument("\"" + text +
                                    "\" is not a place. Use a number, top, up, down or bottom.");
    }
    return std::min(place - 1, last);
}

int move(const std::string& id, const std::string& place) {
    Connection connection;
    const QList<Torrent> torrents = list_all(connection);
    const Torrent torrent = find_one(torrents, id);
    if (torrent.queue_position < 0) {
        throw std::runtime_error(name_of(torrent) + " is not in the queue, because nothing is left "
                                                    "to download.");
    }
    const int last = static_cast<int>(in_queue(torrents).size()) - 1;
    const int position = parse_place(place, torrent.queue_position, last);
    connection.wait<api::Done>([&](auto reply) {
        connection.client().move_in_queue(torrent.id, position, &connection.client(), reply);
    });
    std::cout << "Moved " << name_of(torrent) << " to place " << position + 1 << '\n';
    return 0;
}

api::Settings read_settings(Connection& connection) {
    return connection.wait<api::Settings>(
        [&](auto reply) { connection.client().settings(&connection.client(), reply); });
}

struct LimitsArguments {
    std::string id;
    std::string download_limit;
    std::string upload_limit;
    std::string seed_ratio;
    std::string seed_time;
    bool seed_default = false;
    bool json = false;
};

int limits(const LimitsArguments& arguments) {
    Connection connection;
    const Torrent torrent = find_one(list_all(connection), arguments.id);
    auto limits = connection.wait<api::TorrentLimits>([&](auto reply) {
        connection.client().torrent_limits(torrent.id, &connection.client(), reply);
    });
    const api::TorrentLimits before = limits;
    if (!arguments.download_limit.empty()) {
        limits.download_limit = parse_speed(arguments.download_limit);
    }
    if (!arguments.upload_limit.empty()) {
        limits.upload_limit = parse_speed(arguments.upload_limit);
    }
    if (arguments.seed_default) {
        limits.seeding.reset();
    }
    if (!arguments.seed_ratio.empty() || !arguments.seed_time.empty()) {
        if (!limits.seeding) {
            // Keeps the half that was not named as it is in the settings.
            limits.seeding = read_settings(connection).seeding;
        }
        if (!arguments.seed_ratio.empty()) {
            limits.seeding->ratio = parse_ratio(arguments.seed_ratio);
        }
        if (!arguments.seed_time.empty()) {
            limits.seeding->minutes = parse_minutes(arguments.seed_time);
        }
    }
    if (limits != before) {
        limits = connection.wait<api::TorrentLimits>([&](auto reply) {
            connection.client().set_torrent_limits(torrent.id, limits, &connection.client(), reply);
        });
    }
    if (arguments.json) {
        print_json(QJsonDocument(api::to_json(limits)));
        return 0;
    }
    const std::vector<int> widths{14};
    write_row(std::cout, {"download-limit", limit(limits.download_limit)}, widths);
    write_row(std::cout, {"upload-limit", limit(limits.upload_limit)}, widths);
    if (limits.seeding) {
        write_row(std::cout, {"seed-ratio", ratio_limit(limits.seeding->ratio)}, widths);
        write_row(std::cout, {"seed-time", time_limit(limits.seeding->minutes)}, widths);
    } else {
        write_row(std::cout, {"seeding", "as in \"torrent settings\""}, widths);
    }
    return 0;
}

std::string clock(int minutes) {
    std::ostringstream out;
    out << std::setfill('0') << std::setw(2) << minutes / 60 << ':' << std::setw(2) << minutes % 60;
    return out.str();
}

std::string day_names(const QList<int>& days) {
    constexpr std::array names{"mon", "tue", "wed", "thu", "fri", "sat", "sun"};
    std::string text;
    int count = 0;
    for (int day = 0; day < 7; ++day) {
        if (days.contains(day)) {
            text +=
                (text.empty() ? "" : ",") + std::string(names.at(static_cast<std::size_t>(day)));
            ++count;
        }
    }
    return count == 7 ? "daily" : text;
}

void write_settings(Connection& connection, const api::Settings& settings) {
    connection.wait<api::Settings>([&](auto reply) {
        connection.client().set_settings(settings, &connection.client(), reply);
    });
}

void write_schedule(const QList<api::ScheduleEntry>& schedule) {
    if (schedule.isEmpty()) {
        std::cout << "The schedule is empty. Add to it with \"torrent schedule add\".\n";
        return;
    }
    const std::vector<int> widths{2, 27, 13};
    write_row(std::cout, {"NO", "DAYS", "TIME", "DOES"}, widths);
    for (int index = 0; index < schedule.size(); ++index) {
        const api::ScheduleEntry& entry = schedule[index];
        write_row(std::cout,
                  {std::to_string(index + 1), day_names(entry.days),
                   clock(entry.start) + " - " + clock(entry.end),
                   entry.pause ? "pause everything"
                               : "download-limit " + limit(entry.download_limit) +
                                     ", upload-limit " + limit(entry.upload_limit)},
                  widths);
    }
}

int show_schedule(bool json) {
    Connection connection;
    const api::Settings settings = read_settings(connection);
    if (json) {
        print_json(QJsonDocument(api::list_to_json(settings.schedule)));
    } else {
        write_schedule(settings.schedule);
    }
    return 0;
}

struct ScheduleArguments {
    std::string days = "daily";
    std::string from;
    std::string to;
    std::string download_limit;
    std::string upload_limit;
    bool pause = false;
};

int add_to_schedule(const ScheduleArguments& arguments) {
    api::ScheduleEntry entry;
    for (const int day : parse_days(arguments.days)) {
        entry.days.append(day);
    }
    entry.start = parse_time(arguments.from);
    entry.end = parse_time(arguments.to);
    entry.pause = arguments.pause;
    if (!entry.pause && arguments.download_limit.empty() && arguments.upload_limit.empty()) {
        throw std::runtime_error("Say what to do then: --pause, --download-limit or "
                                 "--upload-limit.");
    }
    Connection connection;
    api::Settings settings = read_settings(connection);
    if (!entry.pause) {
        // A limit that was not named stays as it is in the settings.
        entry.download_limit = arguments.download_limit.empty()
                                   ? settings.download_limit
                                   : parse_speed(arguments.download_limit);
        entry.upload_limit = arguments.upload_limit.empty() ? settings.upload_limit
                                                            : parse_speed(arguments.upload_limit);
    }
    settings.schedule.append(entry);
    write_settings(connection, settings);
    write_schedule(settings.schedule);
    return 0;
}

int remove_from_schedule(int number) {
    Connection connection;
    api::Settings settings = read_settings(connection);
    if (number < 1 || number > settings.schedule.size()) {
        throw std::runtime_error("The schedule has no entry number " + std::to_string(number) +
                                 ".");
    }
    settings.schedule.removeAt(number - 1);
    write_settings(connection, settings);
    write_schedule(settings.schedule);
    return 0;
}

} // namespace

void add_rules_commands(CLI::App& app, std::function<int()>& action) {
    const char* const group = "Rules for background downloads";
    {
        CLI::App* const to =
            app.add_subcommand("queue", "Show the queue, or move a download to another place");
        to->group(group);
        const auto id = std::make_shared<std::string>();
        const auto place = std::make_shared<std::string>();
        const auto json = std::make_shared<bool>();
        CLI::Option* const id_option =
            to->add_option("id", *id, "Start of the id, as shown by \"torrent list\"");
        CLI::Option* const place_option =
            to->add_option("place", *place, "A number, top, up, down or bottom");
        id_option->needs(place_option);
        to->add_flag("--json", *json, "Print JSON for scripts")->excludes(id_option);
        to->callback([&action, id, place, json] {
            action = [id, place, json] {
                return id->empty() ? show_queue(*json) : move(*id, *place);
            };
        });
    }
    {
        CLI::App* const to =
            app.add_subcommand("limits", "Show or change the limits of one torrent");
        to->group(group);
        const auto arguments = std::make_shared<LimitsArguments>();
        to->add_option("id", arguments->id, "Start of the id, as shown by \"torrent list\"")
            ->required();
        to->add_option("--download-limit", arguments->download_limit,
                       "Bytes per second, such as 500K, 1.5M or none");
        to->add_option("--upload-limit", arguments->upload_limit,
                       "Bytes per second, such as 500K, 1.5M or none");
        CLI::Option* const ratio =
            to->add_option("--seed-ratio", arguments->seed_ratio,
                           "Stop seeding after uploading this many times the size, or none");
        CLI::Option* const time =
            to->add_option("--seed-time", arguments->seed_time,
                           "Stop seeding after this long, such as 90m, 12h, 2d or none");
        to->add_flag("--seed-default", arguments->seed_default,
                     "Follow the seeding limits in the settings again")
            ->excludes(ratio)
            ->excludes(time);
        to->add_flag("--json", arguments->json, "Print JSON for scripts");
        to->callback([&action, arguments] { action = [arguments] { return limits(*arguments); }; });
    }
    {
        CLI::App* const to = app.add_subcommand(
            "schedule", "Show or change when other speed limits apply, or everything pauses");
        to->group(group);
        to->require_subcommand(0, 1);
        const auto json = std::make_shared<bool>();
        to->add_flag("--json", *json, "Print JSON for scripts");
        // The callback of a subcommand runs before this one, so this must not replace its action.
        to->callback([&action, to, json] {
            if (to->get_subcommands().empty()) {
                action = [json] { return show_schedule(*json); };
            }
        });

        CLI::App* const add = to->add_subcommand(
            "add", "Add an entry. When several match, the first one in the list applies");
        const auto arguments = std::make_shared<ScheduleArguments>();
        add->add_option("--days", arguments->days, "Days such as mon-fri,sun, or daily")
            ->capture_default_str();
        add->add_option("--from", arguments->from, "Start, such as 09:00")->required();
        add->add_option("--to", arguments->to,
                        "End, such as 17:30. An earlier time than the start is on the next day")
            ->required();
        CLI::Option* const download =
            add->add_option("--download-limit", arguments->download_limit,
                            "Bytes per second, such as 500K, 1.5M or none");
        CLI::Option* const upload = add->add_option("--upload-limit", arguments->upload_limit,
                                                    "Bytes per second, such as 500K, 1.5M or none");
        add->add_flag("--pause", arguments->pause, "Pause all transfers")
            ->excludes(download)
            ->excludes(upload);
        add->callback(
            [&action, arguments] { action = [arguments] { return add_to_schedule(*arguments); }; });

        CLI::App* const remove = to->add_subcommand("remove", "Remove an entry");
        const auto number = std::make_shared<int>();
        remove->add_option("number", *number, "As shown by \"torrent schedule\"")->required();
        remove->callback(
            [&action, number] { action = [number] { return remove_from_schedule(*number); }; });
    }
}

} // namespace torrent::cli
