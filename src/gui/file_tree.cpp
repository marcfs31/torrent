#include "gui/file_tree.h"

#include "gui/format.h"
#include "gui/language.h"
#include "gui/progress_delegate.h"

#include <QHash>
#include <QHeaderView>
#include <QScopedValueRollback>

#include <algorithm>

namespace torrent::gui {

namespace {

enum Column { name_column, size_column, progress_column };
constexpr int progress_role = Qt::UserRole;
constexpr int failed_role = Qt::UserRole + 1;

double fraction(qint64 done, qint64 total) {
    return total > 0 ? static_cast<double>(done) / static_cast<double>(total) : 1.0;
}

struct Totals {
    qint64 size = 0;
    qint64 done = 0;
};

} // namespace

FileTree::FileTree(Mode mode, QWidget* parent) : QTreeWidget(parent), mode_(mode) {
    keep_translated(*this, [this] {
        QStringList headers = {tr("Name"), tr("Size")};
        if (mode_ == Mode::follow) {
            headers << tr("Progress");
        }
        setHeaderLabels(headers);
    });
    if (mode == Mode::follow) {
        setItemDelegateForColumn(progress_column,
                                 new ProgressDelegate(progress_role, failed_role, this));
    }
    setUniformRowHeights(true);
    header()->setStretchLastSection(false);
    header()->setSectionResizeMode(name_column, QHeaderView::Stretch);
    header()->resizeSection(size_column, 100);
    if (mode == Mode::follow) {
        header()->resizeSection(progress_column, 180);
    }
    headerItem()->setTextAlignment(size_column, Qt::AlignRight | Qt::AlignVCenter);
    connect(this, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem*, int column) {
        if (column == name_column && !updating_) {
            // A folder changes its files one at a time. Report them together afterwards.
            QMetaObject::invokeMethod(this, &FileTree::report_changes, Qt::QueuedConnection);
        }
    });
}

void FileTree::set_files(const QList<File>& files) {
    const QScopedValueRollback guard(updating_, true);
    const bool same = files.size() == files_.size() &&
                      std::equal(files.begin(), files.end(), files_.begin(),
                                 [](const File& a, const File& b) { return a.path == b.path; });
    if (!same) {
        build(files);
    }
    refresh(files);
}

void FileTree::build(const QList<File>& files) {
    clear();
    items_.clear();
    files_ = files;
    QHash<QString, QTreeWidgetItem*> folders;
    QList<QTreeWidgetItem*> top;
    for (const File& file : files) {
        QTreeWidgetItem* parent = nullptr;
        const QStringList parts = file.path.split('/', Qt::SkipEmptyParts);
        QString path;
        for (int i = 0; i + 1 < parts.size(); ++i) {
            path += '/' + parts.at(i);
            QTreeWidgetItem*& folder = folders[path];
            if (folder == nullptr) {
                folder = parent != nullptr ? new QTreeWidgetItem(parent) : new QTreeWidgetItem;
                if (parent == nullptr) {
                    top.append(folder);
                }
                folder->setText(name_column, display_text(parts.at(i)));
                folder->setFlags(folder->flags() | Qt::ItemIsUserCheckable |
                                 Qt::ItemIsAutoTristate);
                folder->setTextAlignment(size_column, Qt::AlignRight | Qt::AlignVCenter);
            }
            parent = folder;
        }
        auto* const item = parent != nullptr ? new QTreeWidgetItem(parent) : new QTreeWidgetItem;
        if (parent == nullptr) {
            top.append(item);
        }
        item->setText(name_column, display_text(parts.isEmpty() ? file.path : parts.last()));
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable | Qt::ItemNeverHasChildren);
        item->setCheckState(name_column, file.wanted ? Qt::Checked : Qt::Unchecked);
        item->setTextAlignment(size_column, Qt::AlignRight | Qt::AlignVCenter);
        items_.append(item);
    }
    addTopLevelItems(top);
    if (files.size() <= 100) {
        expandAll();
    } else {
        expandToDepth(0);
    }
}

void FileTree::refresh(const QList<File>& files) {
    QHash<QTreeWidgetItem*, Totals> folders;
    for (int i = 0; i < files.size(); ++i) {
        const File& file = files.at(i);
        QTreeWidgetItem* const item = items_.at(i);
        const bool checked = item->checkState(name_column) == Qt::Checked;
        // Keep a choice that is still waiting to be reported.
        if (checked == files_.at(i).wanted) {
            files_[i].wanted = file.wanted;
            if (checked != file.wanted) {
                item->setCheckState(name_column, file.wanted ? Qt::Checked : Qt::Unchecked);
            }
        }
        files_[i].size = file.size;
        files_[i].done_bytes = file.done_bytes;
        show_size(item, file.size, file.done_bytes);
        for (auto* folder = item->parent(); folder != nullptr; folder = folder->parent()) {
            folders[folder].size += file.size;
            folders[folder].done += file.done_bytes;
        }
    }
    for (auto it = folders.cbegin(); it != folders.cend(); ++it) {
        show_size(it.key(), it->size, it->done);
    }
}

void FileTree::show_size(QTreeWidgetItem* item, qint64 bytes, qint64 done_bytes) const {
    item->setText(size_column, size_text(bytes));
    if (mode_ == Mode::follow) {
        const double done = fraction(done_bytes, bytes);
        item->setData(progress_column, progress_role, done);
        item->setText(progress_column, percent_text(done));
    }
}

void FileTree::set_all_wanted(bool wanted) {
    for (QTreeWidgetItem* const item : items_) {
        item->setCheckState(name_column, wanted ? Qt::Checked : Qt::Unchecked);
    }
}

void FileTree::report_changes() {
    bool changed = false;
    for (int i = 0; i < files_.size(); ++i) {
        const bool wanted = items_.at(i)->checkState(name_column) == Qt::Checked;
        changed = changed || wanted != files_.at(i).wanted;
        files_[i].wanted = wanted;
    }
    if (changed) {
        emit wanted_changed(wanted());
    }
}

QList<int> FileTree::wanted() const {
    QList<int> result;
    for (int i = 0; i < files_.size(); ++i) {
        if (items_.at(i)->checkState(name_column) == Qt::Checked) {
            result.append(files_.at(i).index);
        }
    }
    return result;
}

qint64 FileTree::wanted_bytes() const {
    qint64 total = 0;
    for (int i = 0; i < files_.size(); ++i) {
        total += items_.at(i)->checkState(name_column) == Qt::Checked ? files_.at(i).size : 0;
    }
    return total;
}

} // namespace torrent::gui
