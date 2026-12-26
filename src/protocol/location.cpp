#include "protocol/location.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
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

bool create_data_folder(const QString& folder) {
    const QDir dir(folder);
    if (dir.exists()) {
        return true;
    }
    const QString parent = QFileInfo(folder).path();
    // A program that starts at the same moment can create it first, so check again at the end.
    return QDir().mkpath(parent) &&
           (QDir().mkdir(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner) ||
            dir.exists());
}

QString socket_name(const QString& data_folder, const QString& program) {
    // The service and its clients have to agree, however each of them wrote the path.
    const QString folder = QDir::cleanPath(QDir::fromNativeSeparators(data_folder));
#ifdef Q_OS_WIN
    // Pipes have no folders. The hash keeps users and data folders apart.
    const QByteArray hash =
        QCryptographicHash::hash(folder.toLower().toUtf8(), QCryptographicHash::Sha256);
    const QString name = "torrent-" + QString::fromLatin1(hash.toHex().left(32));
    // Without a suffix for the service, which programs of older versions look for.
    return program == "service" ? name : name + "-" + program;
#else
    return folder + "/" + program + ".sock";
#endif
}

} // namespace torrent
