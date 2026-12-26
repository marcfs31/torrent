#pragma once

#include <QString>

namespace torrent {

// The folder where the service keeps its database, log and socket. The TORRENT_DATA_FOLDER
// environment variable replaces it, which also gives a separate service.
QString data_folder();

// Creates the folder, open only to this user, if it does not exist yet.
bool create_data_folder(const QString& folder);

// The local socket or named pipe of a program that uses this data folder.
QString socket_name(const QString& data_folder, const QString& program = "service");

} // namespace torrent
