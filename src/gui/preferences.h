#pragma once

#include "gui/theme.h"

#include <QString>

namespace torrent::gui {

// Choices about the desktop app itself. The background service keeps the rest, see api::Settings.
struct Preferences {
    QString language; // a code from languages(), or empty to follow the system
    Theme theme = Theme::system;
    bool start_at_login = false;
    bool keep_in_tray = true; // when the window is closed
    bool notify = true;       // when a download finishes or fails
    bool look_for_updates = true;

    bool operator==(const Preferences&) const = default;
};

Preferences load_preferences();

// Returns false if starting at login could not be changed. The rest is saved either way.
bool save_preferences(const Preferences& preferences);

} // namespace torrent::gui
