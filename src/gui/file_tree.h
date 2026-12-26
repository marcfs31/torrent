#pragma once

#include "gui/backend.h"

#include <QTreeWidget>

namespace torrent::gui {

// The files of a torrent as folders, with a check box to choose each one.
class FileTree : public QTreeWidget {
    Q_OBJECT

public:
    enum class Mode { choose, follow }; // follow also shows how much of each file is done

    explicit FileTree(Mode mode, QWidget* parent = nullptr);

    // Changes only what is different when the files are the same as before.
    void set_files(const QList<File>& files);
    void set_all_wanted(bool wanted);

    [[nodiscard]] QList<int> wanted() const; // as File::index
    [[nodiscard]] qint64 wanted_bytes() const;
    [[nodiscard]] int file_count() const { return static_cast<int>(items_.size()); }

signals:
    // The person checked or unchecked files. Holds every file that is wanted now.
    void wanted_changed(const QList<int>& files);

private:
    void build(const QList<File>& files);
    void refresh(const QList<File>& files);
    void show_size(QTreeWidgetItem* item, qint64 bytes, qint64 done_bytes) const;
    void report_changes();

    Mode mode_;
    QList<File> files_;
    QList<QTreeWidgetItem*> items_; // in the same order as files_
    bool updating_ = false;
};

} // namespace torrent::gui
