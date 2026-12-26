#pragma once

#include "protocol/types.h"

#include <QJsonDocument>

#include <iosfwd>
#include <optional>
#include <string>
#include <vector>

// What the commands that talk to the background service share.
namespace torrent::cli {

class Connection;

// Enough of an id to tell torrents apart.
constexpr int short_id = 8;

// Text from a torrent or the service, made safe to print.
std::string safe(const QString& text);

// A speed limit in bytes per second, or "none".
std::string limit(int rate);

// "1.5", "90 min" and such, or "none".
std::string ratio_limit(const std::optional<double>& ratio);
std::string time_limit(const std::optional<int>& minutes);

std::string name_of(const api::Torrent& torrent);

void print_json(const QJsonDocument& document);

// Columns that line up, apart from the last one.
void write_row(std::ostream& out, const std::vector<std::string>& cells,
               const std::vector<int>& widths);

QList<api::Torrent> newest_last(QList<api::Torrent> torrents);
QList<api::Torrent> list_all(Connection& connection);

// The torrent whose id starts with this text. Throws std::runtime_error.
api::Torrent find_one(const QList<api::Torrent>& torrents, const std::string& text);

} // namespace torrent::cli
