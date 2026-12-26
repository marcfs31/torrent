#pragma once

#include <QIcon>

namespace torrent::gui {

enum class Icon { add, resume, pause, remove, settings, folder };

// Toolbar icons drawn in the text color, so they follow light and dark themes.
QIcon icon(Icon kind);

} // namespace torrent::gui
