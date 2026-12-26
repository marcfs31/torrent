#include "gui/torrent_model.h"

#include "gui/format.h"
#include "gui/problem_text.h"

#include <QHash>
#include <QLocale>

#include <algorithm>
#include <limits>

namespace torrent::gui {

namespace {

QString cell_text(const Torrent& torrent, int column) {
    switch (column) {
    case TorrentModel::name:
        return display_text(torrent.name);
    case TorrentModel::size:
        return torrent.total_bytes > 0 ? size_text(torrent.total_bytes) : QString();
    case TorrentModel::progress:
        return percent_text(torrent.progress);
    case TorrentModel::state:
        return state_text(torrent);
    case TorrentModel::download_rate:
        return rate_text(torrent.download_rate);
    case TorrentModel::upload_rate:
        return rate_text(torrent.upload_rate);
    case TorrentModel::time_left:
        return duration_text(seconds_left(torrent));
    case TorrentModel::peers:
        return torrent.peers > 0 ? QLocale().toString(torrent.peers) : QString();
    case TorrentModel::ratio:
        return QLocale().toString(torrent.ratio, 'f', 2);
    case TorrentModel::added:
        return date_text(torrent.added_at);
    case TorrentModel::queue:
        return torrent.queue_position >= 0 ? QLocale().toString(torrent.queue_position + 1)
                                           : QString();
    default:
        return {};
    }
}

QVariant sort_value(const Torrent& torrent, int column) {
    switch (column) {
    case TorrentModel::name:
        return torrent.name;
    case TorrentModel::size:
        return torrent.total_bytes;
    case TorrentModel::progress:
        return torrent.progress;
    case TorrentModel::state:
        return static_cast<int>(torrent.state);
    case TorrentModel::download_rate:
        return torrent.download_rate;
    case TorrentModel::upload_rate:
        return torrent.upload_rate;
    case TorrentModel::time_left: {
        const qint64 seconds = seconds_left(torrent);
        return seconds < 0 ? std::numeric_limits<qint64>::max() : seconds;
    }
    case TorrentModel::peers:
        return torrent.peers;
    case TorrentModel::ratio:
        return torrent.ratio;
    case TorrentModel::added:
        return torrent.added_at;
    case TorrentModel::queue:
        return torrent.queue_position >= 0 ? torrent.queue_position
                                           : std::numeric_limits<int>::max();
    default:
        return {};
    }
}

} // namespace

void TorrentModel::set_torrents(const QList<Torrent>& torrents) {
    QHash<QString, const Torrent*> incoming;
    for (const Torrent& torrent : torrents) {
        incoming.insert(torrent.id, &torrent);
    }
    for (int row = static_cast<int>(torrents_.size()) - 1; row >= 0; --row) {
        const auto found = incoming.constFind(torrents_.at(row).id);
        if (found == incoming.constEnd()) {
            beginRemoveRows({}, row, row);
            torrents_.removeAt(row);
            endRemoveRows();
        } else {
            torrents_[row] = **found;
            incoming.erase(found);
        }
    }
    if (!torrents_.isEmpty()) {
        emit dataChanged(index(0, 0), index(rowCount() - 1, column_count - 1));
    }
    for (const Torrent& torrent : torrents) {
        if (incoming.remove(torrent.id)) {
            beginInsertRows({}, rowCount(), rowCount());
            torrents_.append(torrent);
            endInsertRows();
        }
    }
}

const Torrent* TorrentModel::find(const QString& id) const {
    const auto found = std::find_if(torrents_.begin(), torrents_.end(),
                                    [&](const Torrent& torrent) { return torrent.id == id; });
    return found == torrents_.end() ? nullptr : &*found;
}

int TorrentModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(torrents_.size());
}

int TorrentModel::columnCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : column_count;
}

QVariant TorrentModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid()) {
        return {};
    }
    const Torrent& torrent = torrents_.at(index.row());
    const int column = index.column();
    switch (role) {
    case Qt::DisplayRole:
        return cell_text(torrent, column);
    case Qt::ToolTipRole:
        // Tooltips can be read as HTML, and the text comes from strangers.
        if (column == name) {
            return display_text(torrent.name).toHtmlEscaped();
        }
        if (column == state && !torrent.error.isEmpty()) {
            return problem_text(torrent.error).toHtmlEscaped();
        }
        return {};
    case Qt::TextAlignmentRole: {
        const bool text = column == name || column == state || column == added;
        return QVariant::fromValue(Qt::Alignment(text ? Qt::AlignLeft : Qt::AlignRight) |
                                   Qt::AlignVCenter);
    }
    case sort_role:
        return sort_value(torrent, column);
    case progress_role:
        return torrent.progress;
    case failed_role:
        return torrent.state == State::failed;
    default:
        return {};
    }
}

QVariant TorrentModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal) {
        return {};
    }
    if (role == Qt::TextAlignmentRole) {
        const bool text = section == name || section == state || section == added;
        return QVariant::fromValue(Qt::Alignment(text ? Qt::AlignLeft : Qt::AlignRight) |
                                   Qt::AlignVCenter);
    }
    if (role != Qt::DisplayRole) {
        return {};
    }
    switch (section) {
    case name:
        return tr("Name");
    case size:
        return tr("Size");
    case progress:
        return tr("Progress");
    case state:
        return tr("Status");
    case download_rate:
        return tr("Download");
    case upload_rate:
        return tr("Upload");
    case time_left:
        return tr("Time left");
    case peers:
        return tr("Peers");
    case ratio:
        return tr("Ratio");
    case added:
        return tr("Added");
    case queue:
        return tr("Queue");
    default:
        return {};
    }
}

bool matches(Filter filter, const Torrent& torrent) {
    switch (filter) {
    case Filter::all:
        return true;
    case Filter::downloading:
        return !torrent.finished && torrent.state != State::paused &&
               torrent.state != State::failed;
    case Filter::finished:
        return torrent.finished && torrent.state != State::failed;
    case Filter::paused:
        return torrent.state == State::paused && !torrent.finished;
    case Filter::failed:
        return torrent.state == State::failed;
    }
    return true;
}

TorrentFilterModel::TorrentFilterModel(TorrentModel& model, QObject* parent)
    : QSortFilterProxyModel(parent), model_(model) {
    setSourceModel(&model);
    setSortRole(TorrentModel::sort_role);
}

void TorrentFilterModel::set_filter(Filter filter) {
    filter_ = filter;
    invalidate();
}

void TorrentFilterModel::set_search(const QString& text) {
    search_ = text.trimmed();
    invalidate();
}

bool TorrentFilterModel::filterAcceptsRow(int row, const QModelIndex&) const {
    const Torrent& torrent = model_.at(row);
    return matches(filter_, torrent) && torrent.name.contains(search_, Qt::CaseInsensitive);
}

bool TorrentFilterModel::lessThan(const QModelIndex& left, const QModelIndex& right) const {
    if (left.column() == TorrentModel::name) {
        return QString::localeAwareCompare(left.data(sortRole()).toString(),
                                           right.data(sortRole()).toString()) < 0;
    }
    return QSortFilterProxyModel::lessThan(left, right);
}

} // namespace torrent::gui
