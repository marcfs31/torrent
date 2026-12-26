#include "gui/format.h"

#include "engine/text.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QLocale>

#include <algorithm>
#include <cmath>

namespace torrent::gui {

namespace {

QString tr(const char* text) {
    return QCoreApplication::translate("torrent::gui", text);
}

} // namespace

QString display_text(const QString& text) {
    return QString::fromStdString(printable(text.toStdString()));
}

QString size_text(qint64 bytes) {
    // The command line always has a point here, but the window follows the language.
    return QString::fromStdString(format_bytes(std::max<qint64>(bytes, 0)))
        .replace('.', QLocale().decimalPoint());
}

QString rate_text(qint64 bytes_per_second) {
    return bytes_per_second > 0 ? tr("%1/s").arg(size_text(bytes_per_second)) : QString();
}

QString percent_text(double progress) {
    // Rounds down, so that 100% always means finished.
    const double tenths = std::floor(std::clamp(progress, 0.0, 1.0) * 1000);
    return tr("%1%").arg(QLocale().toString(tenths / 10, 'f', 1));
}

QString state_text(const Torrent& torrent) {
    switch (torrent.state) {
    case State::fetching_details:
        return tr("Getting details");
    case State::checking:
        return tr("Checking files");
    case State::queued:
        return tr("Waiting");
    case State::downloading:
        return tr("Downloading");
    case State::seeding:
        return tr("Seeding");
    case State::paused:
        return torrent.finished ? tr("Finished") : tr("Paused");
    case State::failed:
        return tr("Failed");
    }
    return {};
}

QString duration_text(qint64 seconds) {
    if (seconds < 0) {
        return {};
    }
    if (seconds < 60) {
        return tr("%1 s").arg(seconds);
    }
    const qint64 minutes = seconds / 60;
    if (minutes < 60) {
        return tr("%1 min").arg(minutes);
    }
    const qint64 hours = minutes / 60;
    if (hours < 24) {
        return tr("%1 h %2 min").arg(hours).arg(minutes % 60);
    }
    return tr("%1 d %2 h").arg(hours / 24).arg(hours % 24);
}

qint64 seconds_left(const Torrent& torrent) {
    if (torrent.state != State::downloading || torrent.download_rate <= 0) {
        return -1;
    }
    const qint64 left = std::max<qint64>(torrent.total_bytes - torrent.done_bytes, 0);
    return left / torrent.download_rate;
}

QString date_text(qint64 seconds) {
    return QLocale().toString(QDateTime::fromSecsSinceEpoch(seconds), QLocale::ShortFormat);
}

bool is_magnet(const QString& text) {
    return text.startsWith(QLatin1String("magnet:"), Qt::CaseInsensitive);
}

} // namespace torrent::gui
