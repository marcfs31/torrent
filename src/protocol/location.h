#pragma once

#include <QString>

namespace torrent {

// The folder where the service keeps its database, log and socket. The TORRENT_DATA_FOLDER
// environment variable replaces it, which also gives a separate service.
QString data_folder();

// The local socket or named pipe of the service that uses this data folder.
QString socket_name(const QString& data_folder);

} // namespace torrent
