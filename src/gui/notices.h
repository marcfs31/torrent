#pragma once

#include "gui/backend.h"

#include <QHash>
#include <QSet>

namespace torrent::gui {

// Works out which downloads finished or failed, by comparing each list of torrents with the one
// before it.
class Notices {
public:
    struct News {
        QStringList finished; // names, not safe to show yet
        QStringList failed;
    };

    // Takes the full list. An empty one also stands for a lost connection, so what happened to
    // a torrent while it was missing is not news.
    News update(const QList<Torrent>& torrents);

private:
    QHash<QString, bool> failed_; // for every known torrent
    // Only these can finish. A torrent that was already complete and is checked again is not news.
    QSet<QString> downloading_;
};

} // namespace torrent::gui
