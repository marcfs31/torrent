#pragma once

#include <QMetaType>

namespace torrent::gui {

enum class Theme { system, light, dark };

// Older Qt versions can only follow the system.
bool can_choose_theme();
void apply_theme(Theme theme);

Theme saved_theme();
void save_theme(Theme theme);

} // namespace torrent::gui

Q_DECLARE_METATYPE(torrent::gui::Theme)
