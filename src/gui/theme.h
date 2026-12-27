#pragma once

#include <QMetaType>
#include <QPalette>

namespace torrent::gui {

enum class Theme { system, light, dark };

// Older Qt versions can only follow the system.
bool can_choose_theme();
void apply_theme(Theme theme);

// The dark colors for macOS, where Qt's own ones leave help texts and selected rows hard to see.
struct DarkColors {
    QPalette general;
    QPalette fields; // for text fields and number boxes
};
DarkColors dark_colors(const QPalette& system);

Theme saved_theme();
void save_theme(Theme theme);

} // namespace torrent::gui

Q_DECLARE_METATYPE(torrent::gui::Theme)
