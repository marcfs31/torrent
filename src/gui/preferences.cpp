#include "gui/preferences.h"

#include "gui/language.h"
#include "gui/login_item.h"
#include "gui/update_check.h"

#include <QSettings>

namespace torrent::gui {

Preferences load_preferences() {
    const QSettings settings;
    Preferences preferences;
    preferences.language = saved_language();
    preferences.theme = saved_theme();
    preferences.start_at_login = LoginItem().is_enabled();
    preferences.keep_in_tray = settings.value("keep_in_tray", true).toBool();
    preferences.notify = settings.value("notify", true).toBool();
    preferences.look_for_updates = looks_for_updates();
    return preferences;
}

bool save_preferences(const Preferences& preferences) {
    save_language(preferences.language);
    save_theme(preferences.theme);
    QSettings settings;
    settings.setValue("keep_in_tray", preferences.keep_in_tray);
    settings.setValue("notify", preferences.notify);
    set_looks_for_updates(preferences.look_for_updates);
    LoginItem login;
    return preferences.start_at_login == login.is_enabled() ||
           login.set_enabled(preferences.start_at_login);
}

} // namespace torrent::gui
