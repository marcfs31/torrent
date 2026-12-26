#pragma once

#include "gui/backend.h"

#include <QAbstractTableModel>
#include <QSortFilterProxyModel>

namespace torrent::gui {

// The torrents in the list. Keeps rows in place on updates, so the selection survives.
class TorrentModel : public QAbstractTableModel {
    Q_OBJECT

public:
    enum Column {
        name,
        size,
        progress,
        state,
        download_rate,
        upload_rate,
        time_left,
        peers,
        ratio,
        added,
        queue,
        column_count
    };
    enum Role {
        sort_role = Qt::UserRole,
        progress_role, // 0 to 1
        failed_role
    };

    using QAbstractTableModel::QAbstractTableModel;

    void set_torrents(const QList<Torrent>& torrents);
    [[nodiscard]] const Torrent& at(int row) const { return torrents_.at(row); }
    [[nodiscard]] const Torrent* find(const QString& id) const;
    [[nodiscard]] const QList<Torrent>& torrents() const { return torrents_; }

    [[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] int columnCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] QVariant headerData(int section, Qt::Orientation orientation,
                                      int role) const override;

private:
    QList<Torrent> torrents_;
};

enum class Filter { all, downloading, finished, paused, failed };

bool matches(Filter filter, const Torrent& torrent);

class TorrentFilterModel : public QSortFilterProxyModel {
    Q_OBJECT

public:
    explicit TorrentFilterModel(TorrentModel& model, QObject* parent = nullptr);

    void set_filter(Filter filter);
    void set_search(const QString& text);

protected:
    [[nodiscard]] bool filterAcceptsRow(int row, const QModelIndex& parent) const override;
    [[nodiscard]] bool lessThan(const QModelIndex& left, const QModelIndex& right) const override;

private:
    TorrentModel& model_;
    Filter filter_ = Filter::all;
    QString search_;
};

} // namespace torrent::gui
