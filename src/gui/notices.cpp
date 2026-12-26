#include "gui/notices.h"

#include <utility>

namespace torrent::gui {

Notices::News Notices::update(const QList<Torrent>& torrents) {
    News news;
    const QHash<QString, bool> failed_before = std::exchange(failed_, {});
    const QSet<QString> downloading_before = std::exchange(downloading_, {});
    for (const Torrent& torrent : torrents) {
        const bool failed = torrent.state == State::failed;
        failed_.insert(torrent.id, failed);
        if (failed && !failed_before.value(torrent.id, true)) {
            news.failed << torrent.name;
        }
        const bool was_downloading = downloading_before.contains(torrent.id);
        if (torrent.finished) {
            if (was_downloading) {
                news.finished << torrent.name;
            }
        } else if (was_downloading || torrent.state == State::fetching_details ||
                   torrent.state == State::queued || torrent.state == State::downloading) {
            downloading_.insert(torrent.id);
        }
    }
    return news;
}

} // namespace torrent::gui
