#pragma once

#include <QIcon>

namespace torrent::gui {

enum class Icon { add, resume, pause, remove, settings, folder };

// Toolbar icons drawn in the text color, so they follow light and dark themes.
QIcon icon(Icon kind);

// The app's own icon, in color.
QIcon app_icon();

// The one for the system tray. On macOS it is a shape that the system colors.
QIcon tray_icon();

} // namespace torrent::gui
