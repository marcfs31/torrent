#pragma once

#include <QStyledItemDelegate>

namespace torrent::gui {

// Draws a progress bar from a value between 0 and 1.
class ProgressDelegate : public QStyledItemDelegate {
    Q_OBJECT

public:
    ProgressDelegate(int progress_role, int failed_role, QObject* parent)
        : QStyledItemDelegate(parent), progress_role_(progress_role), failed_role_(failed_role) {}

    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option,
                                 const QModelIndex& index) const override;
    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;

private:
    int progress_role_;
    int failed_role_;
};

} // namespace torrent::gui
