#include "gui/tray.h"

#include "gui/format.h"
#include "gui/icons.h"
#include "gui/language.h"
#include "gui/main_window.h"
#include "gui/preferences.h"

#include <QCoreApplication>
#include <QSettings>

namespace torrent::gui {

Tray::Tray(Backend& backend, MainWindow& window, QObject* parent)
    : QObject(parent), backend_(backend), window_(window), status_(menu_.addAction(QString())),
      add_(nullptr), icon_(tray_icon()) {
    status_->setEnabled(false);
    menu_.addSeparator();
    QAction* const open = menu_.addAction(QString());
    connect(open, &QAction::triggered, &window_, &MainWindow::bring_to_front);
    add_ = menu_.addAction(QString());
    connect(add_, &QAction::triggered, &window_, [this] {
        window_.bring_to_front();
        window_.add_from_clipboard();
    });
    menu_.addSeparator();
    QAction* const quit = menu_.addAction(QString());
    connect(quit, &QAction::triggered, qApp, &QCoreApplication::quit);

    keep_translated(menu_, [this, open, quit] {
        open->setText(tr("&Open Fors Torrent"));
        add_->setText(tr("&Add torrent…"));
        quit->setText(tr("&Quit"));
    });

    icon_.setContextMenu(&menu_);
#ifndef Q_OS_MACOS // where a click opens the menu
    connect(&icon_, &QSystemTrayIcon::activated, &window_,
            [this](QSystemTrayIcon::ActivationReason reason) {
                if (reason == QSystemTrayIcon::Trigger) {
                    window_.bring_to_front();
                }
            });
#endif
    connect(&icon_, &QSystemTrayIcon::messageClicked, &window_, &MainWindow::bring_to_front);
    connect(&backend_, &Backend::torrents_changed, this, &Tray::show_torrents);
    connect(
        &backend_, &Backend::connection_changed, this,
        [this](bool connected, const QString& problem) {
            if (!connected && !problem.isEmpty()) {
                notify(
                    tr("Downloads are not running"),
                    tr("Fors Torrent lost its background service. Open the window to try again."),
                    QSystemTrayIcon::Warning);
            }
        });
    show_torrents({});
    icon_.show();
}

bool Tray::is_available() {
    return QSystemTrayIcon::isSystemTrayAvailable();
}

void Tray::explain_closing() {
    QSettings settings;
    if (!settings.value("explained_closing").toBool()) {
        settings.setValue("explained_closing", true);
        icon_.showMessage(tr("Fors Torrent is still running"),
                          tr("Downloads continue. To stop them, choose Quit in the menu of this "
                             "icon."),
                          QSystemTrayIcon::Information);
    }
}

void Tray::show_torrents(const QList<Torrent>& torrents) {
    const bool connected = backend_.is_connected();
    qint64 down = 0;
    qint64 up = 0;
    for (const Torrent& torrent : torrents) {
        down += torrent.download_rate;
        up += torrent.upload_rate;
    }
    const QString status =
        connected ? tr("Download %1/s, upload %2/s").arg(size_text(down), size_text(up))
                  : tr("Not connected");
    status_->setText(status);
    icon_.setToolTip(tr("Fors Torrent") + "\n" + status);
    add_->setEnabled(connected);

    // The name goes in the title, because some Linux desktops read the text below it as HTML.
    const auto title = [](const QStringList& names, const QString& several) {
        constexpr qsizetype longest = 100;
        const QString name = display_text(names.first());
        return names.size() > 1         ? several.arg(names.size())
               : name.size() <= longest ? name
                                        : name.left(longest) + "…";
    };
    const Notices::News news = notices_.update(torrents);
    if (!news.finished.isEmpty()) {
        notify(title(news.finished, tr("%1 torrents")), tr("Download finished."),
               QSystemTrayIcon::Information);
    }
    if (!news.failed.isEmpty()) {
        notify(title(news.failed, tr("%1 torrents")),
               tr("The download stopped because of a problem. Open Fors Torrent to see why."),
               QSystemTrayIcon::Warning);
    }
}

void Tray::notify(const QString& title, const QString& text, QSystemTrayIcon::MessageIcon kind) {
    // Someone who is looking at the window can already see it.
    if (load_preferences().notify && !window_.isActiveWindow()) {
        icon_.showMessage(title, text, kind);
    }
}

} // namespace torrent::gui
