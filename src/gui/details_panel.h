#pragma once

#include "gui/backend.h"

#include <QTabWidget>

class QGridLayout;
class QLabel;
class QTableWidget;

namespace torrent::gui {

class FileTree;

// Tabs about the torrent that is selected in the list.
class DetailsPanel : public QTabWidget {
    Q_OBJECT

public:
    explicit DetailsPanel(QWidget* parent = nullptr);

    // Null when no torrent is selected.
    void set_torrent(const Torrent* torrent);
    // Ignored when they are about another torrent.
    void set_files(const QString& id, const QList<File>& files);
    void set_peers(const QString& id, const QList<Peer>& peers);

signals:
    void wanted_changed(const QString& id, const QList<int>& files);

private:
    QLabel* add_field(QGridLayout& grid, int row, int column, const QString& label);
    void show_peers(const QList<Peer>& peers);

    QString id_;
    QLabel* name_;
    QLabel* state_ = nullptr;
    QLabel* error_ = nullptr;
    QLabel* error_label_ = nullptr;
    QLabel* folder_ = nullptr;
    QLabel* downloaded_ = nullptr;
    QLabel* uploaded_ = nullptr;
    QLabel* ratio_ = nullptr;
    QLabel* time_left_ = nullptr;
    QLabel* added_ = nullptr;
    QLabel* hash_ = nullptr;
    FileTree* files_;
    QTableWidget* peers_;
};

} // namespace torrent::gui
