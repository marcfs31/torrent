#pragma once

#include "gui/backend.h"

#include <QString>

namespace torrent::gui {

// Makes a name from a torrent safe to show. Qt can still read the result as HTML, so labels
// and message boxes that show it must use Qt::PlainText.
QString display_text(const QString& text);

QString size_text(qint64 bytes);
QString rate_text(qint64 bytes_per_second); // empty when there is no traffic
QString percent_text(double progress);
QString state_text(const Torrent& torrent);
QString date_text(qint64 seconds); // from seconds since 1970
QString duration_text(qint64 seconds);

// Seconds until the download finishes, or -1 if that is not known.
qint64 seconds_left(const Torrent& torrent);

// True for a magnet link. The scheme can be in any case.
bool is_magnet(const QString& text);

} // namespace torrent::gui
