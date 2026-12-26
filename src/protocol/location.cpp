#include "protocol/location.h"

#include <QCryptographicHash>
#include <QDir>
#include <QStandardPaths>

namespace torrent {

QString data_folder() {
    const QString chosen = qEnvironmentVariable("TORRENT_DATA_FOLDER");
    if (!chosen.isEmpty()) {
        return QDir::cleanPath(QDir(chosen).absolutePath());
    }
#ifdef Q_OS_LINUX
    const QString name = "torrent";
#else
    const QString name = "Torrent";
#endif
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/" + name;
}

QString socket_name(const QString& data_folder) {
#ifdef Q_OS_WIN
    // Pipes have no folders. The hash keeps users and data folders apart.
    const QByteArray hash =
        QCryptographicHash::hash(data_folder.toLower().toUtf8(), QCryptographicHash::Sha256);
    return "torrent-" + QString::fromLatin1(hash.toHex().left(32));
#else
    // The data folder is only open to its owner, so nobody else can reach or replace the socket.
    return data_folder + "/service.sock";
#endif
}

} // namespace torrent
