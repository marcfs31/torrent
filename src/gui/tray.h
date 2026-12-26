#pragma once

#include "gui/notices.h"

#include <QMenu>
#include <QObject>
#include <QSystemTrayIcon>

namespace torrent::gui {

class MainWindow;

// The icon in the system tray, or in the menu bar on macOS, and the notifications that it shows.
class Tray : public QObject {
    Q_OBJECT

public:
    Tray(Backend& backend, MainWindow& window, QObject* parent = nullptr);

    // Some Linux desktops have no tray, or start it only after this app.
    [[nodiscard]] static bool is_available();
    // Tells the user, the first time only, that closing the window did not stop anything.
    void explain_closing();

private:
    void show_torrents(const QList<Torrent>& torrents);
    void notify(const QString& title, const QString& text, QSystemTrayIcon::MessageIcon kind);

    Backend& backend_;
    MainWindow& window_;
    QMenu menu_;
    QAction* status_;
    QAction* add_;
    QSystemTrayIcon icon_;
    Notices notices_;
};

} // namespace torrent::gui
