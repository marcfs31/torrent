#pragma once

#include <QString>

namespace torrent::gui {

// The system's note to start this app, without its window, when the user logs in.
class LoginItem {
public:
    LoginItem();
    // Tests use their own location and program. The location is a folder, or on Windows a
    // registry key.
    LoginItem(QString location, QString program);

    [[nodiscard]] bool is_enabled() const;
    // Returns false if the system refused.
    [[nodiscard]] bool set_enabled(bool enabled);
    // Corrects the note after the app was moved to another folder.
    void refresh();

private:
    QString location_;
    QString program_;
};

} // namespace torrent::gui
