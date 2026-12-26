#include "gui/icons.h"

#include <QGuiApplication>
#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPixmap>

#include <utility>

namespace torrent::gui {

namespace {

// Drawn on a 24 by 24 grid.
void draw(QPainter& painter, Icon kind) {
    switch (kind) {
    case Icon::add:
        painter.drawLine(QPointF(12, 5), QPointF(12, 19));
        painter.drawLine(QPointF(5, 12), QPointF(19, 12));
        break;
    case Icon::resume:
        painter.drawPolygon(QPolygonF({{8, 5}, {19, 12}, {8, 19}}));
        break;
    case Icon::pause:
        painter.drawLine(QPointF(9, 6), QPointF(9, 18));
        painter.drawLine(QPointF(15, 6), QPointF(15, 18));
        break;
    case Icon::remove:
        painter.drawLine(QPointF(5, 7), QPointF(19, 7));
        painter.drawPolyline(QPolygonF({{9.5, 7}, {9.5, 4.5}, {14.5, 4.5}, {14.5, 7}}));
        painter.drawPolyline(QPolygonF({{7, 7}, {8, 19.5}, {16, 19.5}, {17, 7}}));
        break;
    case Icon::settings:
        for (const auto& [y, knob] :
             {std::pair(6.5, 15.0), std::pair(12.0, 8.5), std::pair(17.5, 14.0)}) {
            painter.drawLine(QPointF(4, y), QPointF(knob - 2, y));
            painter.drawLine(QPointF(knob + 2, y), QPointF(20, y));
            painter.drawEllipse(QPointF(knob, y), 2, 2);
        }
        break;
    case Icon::folder: {
        QPainterPath path(QPointF(4, 18.5));
        path.lineTo(4, 5.5);
        path.lineTo(9.5, 5.5);
        path.lineTo(11.5, 8);
        path.lineTo(20, 8);
        path.lineTo(20, 18.5);
        path.closeSubpath();
        painter.drawPath(path);
        break;
    }
    }
}

class ShapeEngine : public QIconEngine {
public:
    explicit ShapeEngine(Icon kind) : kind_(kind) {}

    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State) override {
        const auto group = mode == QIcon::Disabled ? QPalette::Disabled : QPalette::Active;
        const auto role =
            mode == QIcon::Selected ? QPalette::HighlightedText : QPalette::WindowText;
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->translate(rect.topLeft());
        painter->scale(rect.width() / 24.0, rect.height() / 24.0);
        painter->setPen(QPen(QGuiApplication::palette().color(group, role), 1.8, Qt::SolidLine,
                             Qt::RoundCap, Qt::RoundJoin));
        draw(*painter, kind_);
        painter->restore();
    }

    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        QPixmap pixmap(size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        paint(&painter, QRect(QPoint(0, 0), size), mode, state);
        return pixmap;
    }

    [[nodiscard]] QIconEngine* clone() const override { return new ShapeEngine(kind_); }

private:
    Icon kind_;
};

// An arrow into a tray.
void draw_download(QPainter& painter, const QColor& color) {
    painter.setPen(QPen(color, 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    painter.drawLine(QPointF(12, 5.5), QPointF(12, 14));
    painter.drawPolyline(QPolygonF({{8, 10.5}, {12, 14.5}, {16, 10.5}}));
    painter.drawLine(QPointF(7, 18.5), QPointF(17, 18.5));
}

// Has fixed sizes, because system trays ask which ones there are.
template <class Draw> QIcon drawn_icon(Draw draw) {
    QIcon icon;
    for (const int size : {16, 22, 24, 32, 44, 48, 64, 128, 256}) {
        QPixmap pixmap(size, size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.scale(size / 24.0, size / 24.0);
        draw(painter);
        painter.end();
        icon.addPixmap(pixmap);
    }
    return icon;
}

} // namespace

QIcon icon(Icon kind) {
    return QIcon(new ShapeEngine(kind));
}

QIcon app_icon() {
    return drawn_icon([](QPainter& painter) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0x25, 0x63, 0xeb));
        painter.drawRoundedRect(QRectF(1, 1, 22, 22), 5, 5);
        draw_download(painter, Qt::white);
    });
}

QIcon tray_icon() {
#ifdef Q_OS_MACOS
    QIcon shape = drawn_icon([](QPainter& painter) { draw_download(painter, Qt::black); });
    shape.setIsMask(true);
    return shape;
#else
    return app_icon();
#endif
}

} // namespace torrent::gui
