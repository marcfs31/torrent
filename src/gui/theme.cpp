#include "gui/theme.h"

#include <QGuiApplication>
#include <QSettings>
#include <QStyleHints>

#include <algorithm>

namespace torrent::gui {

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
}

Theme saved_theme() {
    return static_cast<Theme>(std::clamp(QSettings().value("theme", 0).toInt(), 0, 2));
}

void save_theme(Theme theme) {
    QSettings().setValue("theme", static_cast<int>(theme));
}

} // namespace torrent::gui
