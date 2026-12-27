#include "gui/theme.h"

#include <QApplication>
#include <QSettings>
#include <QStyleHints>

#include <algorithm>

namespace torrent::gui {

namespace {

#ifdef Q_OS_MACOS
void apply_colors() {
    // Gives back the colors of the system, which are also the start for the dark ones.
    QApplication::setPalette(QPalette());
    if (QGuiApplication::styleHints()->colorScheme() != Qt::ColorScheme::Dark) {
        return;
    }
    // The colors for lists, because only those have the accent color for selected rows.
    const DarkColors colors = dark_colors(QApplication::palette("QAbstractItemView"));
    QApplication::setPalette(colors.general);
    // After the general ones, because setting those clears the ones for single classes.
    QApplication::setPalette(colors.fields, "QLineEdit");
    QApplication::setPalette(colors.fields, "QAbstractSpinBox");
}
#endif

} // namespace

bool can_choose_theme() {
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    return true;
#else
    return false;
#endif
}

void apply_theme([[maybe_unused]] Theme theme) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    const auto scheme = theme == Theme::light  ? Qt::ColorScheme::Light
                        : theme == Theme::dark ? Qt::ColorScheme::Dark
                                               : Qt::ColorScheme::Unknown;
    QGuiApplication::styleHints()->setColorScheme(scheme);
#endif
#ifdef Q_OS_MACOS
    // The system can also change between light and dark while the app runs.
    static const auto follow = QObject::connect(
        QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, qApp, &apply_colors);
    Q_UNUSED(follow)
    apply_colors();
#endif
}

DarkColors dark_colors(const QPalette& system) {
    QPalette colors = system;
    const QColor text(0xEC, 0xEC, 0xEC);
    colors.setColor(QPalette::Window, QColor(0x32, 0x32, 0x32));
    colors.setColor(QPalette::Base, QColor(0x29, 0x29, 0x29));
    colors.setColor(QPalette::AlternateBase, QColor(0x31, 0x31, 0x31));
    colors.setColor(QPalette::PlaceholderText, QColor(0xBC, 0xBC, 0xBC));
    for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) {
        colors.setColor(role, text);
        colors.setColor(QPalette::Disabled, role, QColor(0x8C, 0x8C, 0x8C));
    }
    // Lists without the focus, such as the filters while a dialog is open.
    for (const auto group : {QPalette::Inactive, QPalette::Disabled}) {
        colors.setColor(group, QPalette::Highlight, QColor(0x55, 0x55, 0x55));
        colors.setColor(group, QPalette::HighlightedText, text);
    }
    // Sets every color, because Qt drops the ones for single classes when it fills in the others.
    for (const auto group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        for (int role = 0; role < QPalette::NColorRoles; ++role) {
            const auto color = static_cast<QPalette::ColorRole>(role);
            colors.setBrush(group, color, colors.brush(group, color));
        }
    }
    QPalette fields = colors;
    fields.setColor(QPalette::Base, QColor(0x48, 0x48, 0x48));
    fields.setColor(QPalette::Disabled, QPalette::Base, QColor(0x3A, 0x3A, 0x3A));
    return {colors, fields};
}

Theme saved_theme() {
    return static_cast<Theme>(std::clamp(QSettings().value("theme", 0).toInt(), 0, 2));
}

void save_theme(Theme theme) {
    QSettings().setValue("theme", static_cast<int>(theme));
}

} // namespace torrent::gui
