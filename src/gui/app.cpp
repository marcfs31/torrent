#include "gui/app.h"

#include "gui/format.h"
#include "gui/main_window.h"
#include "gui/preferences.h"
#include "web/web_link.h"

#include <QApplication>
#include <QDeadlineTimer>
#include <QFileInfo>
#include <QFileOpenEvent>
#include <QTimer>
#include <QUrl>

#include <chrono>

using namespace std::chrono_literals;

namespace torrent::gui {

QString source_from_argument(const QString& argument) {
    if (is_magnet(argument) || is_web_link(argument)) {
        return argument;
    }
    const QUrl url(argument);
    return QFileInfo(url.isLocalFile() ? url.toLocalFile() : argument).absoluteFilePath();
}

App::App(Backend& backend, MainWindow& window)
    : backend_(backend), window_(window), tray_(std::make_unique<Tray>(backend, window)) {
    QApplication::setQuitOnLastWindowClosed(false);
    connect(&window_, &MainWindow::closed, this, &App::window_closed);
    qApp->installEventFilter(this);
}

void App::start(bool hidden) {
    running_.start();
    backend_.start();
    if (!hidden) {
        window_.show();
        return;
    }
    // At login the tray can appear later than this app.
    QTimer::singleShot(30s, this, [this] {
        if (!window_.isVisible() && !Tray::is_available()) {
            leave();
        }
    });
}

void App::open(const QStringList& sources) {
    window_.bring_to_front();
    for (const QString& source : sources) {
        window_.open_source(source);
    }
}

void App::window_closed() {
    if (quitting_) {
        return;
    }
    if (load_preferences().keep_in_tray && Tray::is_available()) {
        tray_->explain_closing();
    } else {
        leave();
    }
}

void App::leave() {
    keep_service_ = true;
    QCoreApplication::exit(0);
}

void App::finish() {
    tray_.reset();
    window_.hide();
    if (keep_service_) {
        return;
    }
    bool stopped = false;
    connect(&backend_, &Backend::stopped, this, [&stopped] { stopped = true; });
    backend_.shut_down();
    const QDeadlineTimer deadline(15s);
    while (!stopped && !deadline.hasExpired()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    }
    disconnect(&backend_, &Backend::stopped, this, nullptr);
}

bool App::eventFilter(QObject* watched, QEvent* event) {
    if (watched != qApp) {
        return false;
    }
    switch (event->type()) {
    case QEvent::Quit:
        quitting_ = true; // closes the window next
        break;
    case QEvent::FileOpen: { // how macOS opens links and files
        const auto* const open_event = static_cast<QFileOpenEvent*>(event);
        open({open_event->file().isEmpty() ? open_event->url().toString(QUrl::FullyEncoded)
                                           : open_event->file()});
        return true;
    }
#ifdef Q_OS_MACOS
    case QEvent::ApplicationActivate:
        // A click on the Dock icon. Starting up also activates the app.
        if (running_.isValid() && running_.hasExpired(3000) && !window_.isVisible() && !quitting_) {
            window_.bring_to_front();
        }
        break;
#endif
    default:
        break;
    }
    return false;
}

} // namespace torrent::gui
