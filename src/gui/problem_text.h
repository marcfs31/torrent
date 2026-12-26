#pragma once

#include <QString>

namespace torrent::gui {

// A problem that the background service reported, translated and safe to show like display_text().
// The service only speaks English, because the command line shows the same messages. A message
// that is not known here is shown as it came.
QString problem_text(const QString& message);

} // namespace torrent::gui
