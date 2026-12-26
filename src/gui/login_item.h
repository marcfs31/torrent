#pragma once

#include <QString>

namespace torrent::gui {

// The file that starts this app. For an AppImage that is the AppImage itself, because the program
// inside it runs from a folder that is only there meanwhile.
[[nodiscard]] QString program_to_start();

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
