#include "gui/main_window.h"

#include "engine/engine.h"

#include <QAction>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>

namespace torrent {

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle(tr("Torrent"));
    resize(960, 600);

    auto* const empty = new QLabel(tr("No torrents yet"), this);
    empty->setObjectName("emptyState");
    empty->setAlignment(Qt::AlignCenter);
    setCentralWidget(empty);

    QMenu* const file = menuBar()->addMenu(tr("&File"));
    QAction* const quit = file->addAction(tr("&Quit"), this, &QWidget::close);
    quit->setShortcut(QKeySequence::Quit);
    quit->setMenuRole(QAction::QuitRole);

    QMenu* const help = menuBar()->addMenu(tr("&Help"));
    QAction* const about = help->addAction(tr("&About Torrent"), this, &MainWindow::show_about);
    about->setMenuRole(QAction::AboutRole);
    QAction* const about_qt = help->addAction(tr("About &Qt"));
    about_qt->setMenuRole(QAction::AboutQtRole);
    connect(about_qt, &QAction::triggered, this, [this] { QMessageBox::aboutQt(this); });
}

void MainWindow::show_about() {
    QMessageBox::about(
        this, tr("About Torrent"),
        tr("<h3>Torrent %1</h3>"
           "<p>Copyright © 2026 Marc Fors. All rights reserved.</p>"
           "<p>Uses the Qt %2 libraries under the GNU LGPL version 3, and libtorrent %3.</p>"
           "<p>The licenses folder installed with the app has the full license texts.</p>")
            .arg(QStringLiteral(TORRENT_APP_VERSION), QString::fromLatin1(qVersion()),
                 QString::fromStdString(Engine::library_version())));
}

} // namespace torrent
