#include "gui/progress_delegate.h"

#include <QApplication>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>

namespace torrent::gui {

// Rows take the height of their tallest cell, so this spaces out the whole list.
QSize ProgressDelegate::sizeHint(const QStyleOptionViewItem& option,
                                 const QModelIndex& index) const {
    QSize size = QStyledItemDelegate::sizeHint(option, index);
    size.setHeight(std::max(size.height(), option.fontMetrics.height() + 10));
    return size;
}

void ProgressDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                             const QModelIndex& index) const {
    QStyleOptionViewItem item = option;
    initStyleOption(&item, index);
    const QString text = item.text;
    item.text.clear();
    const QStyle* const style =
        item.widget != nullptr ? item.widget->style() : QApplication::style();
    style->drawControl(QStyle::CE_ItemViewItem, &item, painter, item.widget);

    const auto group = !(item.state & QStyle::State_Enabled) ? QPalette::Disabled
                       : (item.state & QStyle::State_Active) ? QPalette::Active
                                                             : QPalette::Inactive;
    const bool selected = item.state & QStyle::State_Selected;
    const QColor foreground =
        item.palette.color(group, selected ? QPalette::HighlightedText : QPalette::Text);
    QColor track = foreground;
    track.setAlphaF(0.18F);
    QColor fill = selected ? foreground : item.palette.color(QPalette::Active, QPalette::Highlight);
    if (index.data(failed_role_).toBool() && !selected) {
        fill = QColor(0xD1, 0x3B, 0x3B);
    }

    // The bar and its text sit side by side, so the text is readable on any color.
    const QRect area = item.rect.adjusted(6, 0, -6, 0);
    const int text_width = item.fontMetrics.horizontalAdvance(QStringLiteral("100.0%")) + 6;
    const QRectF bar(area.left(), area.center().y() - 2, std::max(area.width() - text_width, 0), 6);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(track);
    painter->drawRoundedRect(bar, 3, 3);
    const double progress = std::clamp(index.data(progress_role_).toDouble(), 0.0, 1.0);
    if (progress > 0) {
        QPainterPath outline;
        outline.addRoundedRect(bar, 3, 3);
        painter->setClipPath(outline);
        painter->fillRect(QRectF(bar.topLeft(), QSizeF(bar.width() * progress, bar.height())),
                          fill);
        painter->setClipping(false);
    }
    painter->setPen(foreground);
    painter->setFont(item.font);
    painter->drawText(area, Qt::AlignRight | Qt::AlignVCenter, text);
    painter->restore();
}

} // namespace torrent::gui
