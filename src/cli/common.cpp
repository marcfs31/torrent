#include "cli/common.h"

#include "cli/connection.h"
#include "engine/text.h"

#include <algorithm>
#include <iomanip>
#include <iostream>
#include <locale>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <tuple>

namespace torrent::cli {

std::string safe(const QString& text) {
    return printable(text.toStdString());
}

std::string limit(int rate) {
    return rate > 0 ? format_bytes(rate) + "/s" : "none";
}

std::string ratio_limit(const std::optional<double>& ratio) {
    if (!ratio) {
        return "none";
    }
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << *ratio;
    return out.str();
}

std::string time_limit(const std::optional<int>& minutes) {
    if (!minutes) {
        return "none";
    }
    constexpr int hour = 60;
    constexpr int day = 24 * hour;
    if (*minutes >= day && *minutes % day == 0) {
        return std::to_string(*minutes / day) + " d";
    }
    if (*minutes >= hour && *minutes % hour == 0) {
        return std::to_string(*minutes / hour) + " h";
    }
    return std::to_string(*minutes) + " min";
}

std::string name_of(const api::Torrent& torrent) {
    return torrent.name.isEmpty() ? torrent.id.toStdString() : safe(torrent.name);
}

void print_json(const QJsonDocument& document) {
    std::cout << document.toJson(QJsonDocument::Indented).toStdString();
}

void write_row(std::ostream& out, const std::vector<std::string>& cells,
               const std::vector<int>& widths) {
    for (std::size_t column = 0; column < cells.size(); ++column) {
        if (column < widths.size()) {
            out << std::left << std::setw(widths[column]) << cells[column] << "  ";
        } else {
            out << cells[column];
        }
    }
    out << '\n';
}

QList<api::Torrent> newest_last(QList<api::Torrent> torrents) {
    std::sort(torrents.begin(), torrents.end(), [](const api::Torrent& a, const api::Torrent& b) {
        return std::tie(a.added_at, a.id) < std::tie(b.added_at, b.id);
    });
    return torrents;
}

QList<api::Torrent> list_all(Connection& connection) {
    return newest_last(connection.wait<QList<api::Torrent>>(
        [&](auto reply) { connection.client().list(&connection.client(), reply); }));
}

api::Torrent find_one(const QList<api::Torrent>& torrents, const std::string& text) {
    const QString start = QString::fromStdString(text).toLower();
    QList<api::Torrent> found;
    for (const api::Torrent& torrent : torrents) {
        if (!start.isEmpty() && torrent.id.startsWith(start)) {
            found.append(torrent);
        }
    }
    if (found.isEmpty()) {
        throw std::runtime_error("No torrent has the id " + text + ". See \"torrent list\".");
    }
    if (found.size() > 1) {
        throw std::runtime_error("Several torrents have an id that starts with " + text +
                                 ". Use more of it.");
    }
    return found.first();
}

} // namespace torrent::cli
