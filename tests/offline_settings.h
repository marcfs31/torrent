#pragma once

#include "protocol/json.h"
#include "seeder.h"
#include "service/database.h"

#include <QJsonDocument>
#include <QString>

// Keeps a real service in this data folder away from the internet, and from the port of any
// other. Call it before the service starts.
inline void store_offline_settings(const QString& data_folder, const QString& downloads) {
    torrent::Database database((data_folder + "/torrents.db").toStdString());
    torrent::api::Settings settings;
    settings.download_folder = downloads;
    settings.listen_port = free_port(); // local_address() says why not 0
    settings.discovery = false;
    database.store_setting("general",
                           QJsonDocument(torrent::api::to_json(settings)).toJson().toStdString());
}
