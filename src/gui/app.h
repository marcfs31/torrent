#pragma once

#include "gui/tray.h"

#include <QElapsedTimer>
#include <QObject>
#include <QStringList>

#include <memory>

namespace torrent::gui {

// The magnet link or full path in a program argument, which can also be a file:// address.
QString source_from_argument(const QString& argument);

// Decides when the window shows, and when the app and the background service end:
// closing the window leaves the downloads running, and quitting stops them.
class App : public QObject {
    Q_OBJECT

public:
    App(Backend& backend, MainWindow& window);

    // Connects to the service. A hidden start shows only the tray icon.
    void start(bool hidden);
    // Shows the window, and the add dialog for each source.
    void open(const QStringList& sources);
    // Call this after the event loop has ended. Waits for the service to save and stop, unless
    // only the window was closed.
    void finish();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void window_closed();
    void leave();

    Backend& backend_;
    MainWindow& window_;
    std::unique_ptr<Tray> tray_;
    QElapsedTimer running_;
    bool quitting_ = false;
    bool keep_service_ = false;
};

} // namespace torrent::gui
