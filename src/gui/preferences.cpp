#include "gui/preferences.h"

#include "gui/login_item.h"

#include <QSettings>

namespace torrent::gui {

Preferences load_preferences() {
    const QSettings settings;
    Preferences preferences;
    preferences.theme = saved_theme();
    preferences.start_at_login = LoginItem().is_enabled();
    preferences.keep_in_tray = settings.value("keep_in_tray", true).toBool();
    preferences.notify = settings.value("notify", true).toBool();
    return preferences;
}

bool save_preferences(const Preferences& preferences) {
    save_theme(preferences.theme);
    QSettings settings;
    settings.setValue("keep_in_tray", preferences.keep_in_tray);
    settings.setValue("notify", preferences.notify);
    LoginItem login;
    return preferences.start_at_login == login.is_enabled() ||
           login.set_enabled(preferences.start_at_login);
}

} // namespace torrent::gui
