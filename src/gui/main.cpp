#include "gui/main_window.h"
#include "gui/sample_backend.h"
#include "gui/service_backend.h"
#include "gui/theme.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>

#include <memory>

int main(int argc, char** argv) {
    const QApplication app(argc, argv);
    QApplication::setApplicationName("Torrent");
    QApplication::setOrganizationName("Torrent");
    QApplication::setOrganizationDomain("marcfs31.github.io");
    QApplication::setApplicationVersion(TORRENT_APP_VERSION);

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    // Lets the build check that a finished package can really open its window.
    const QCommandLineOption smoke_test("smoke-test", "Open the window, then exit.");
    parser.addOption(smoke_test);
    const QCommandLineOption demo("demo", "Show made-up torrents. Nothing is downloaded.");
    parser.addOption(demo);
    parser.process(app);

    torrent::gui::apply_theme(torrent::gui::saved_theme());
    std::unique_ptr<torrent::gui::Backend> backend;
    if (parser.isSet(demo)) {
        backend = std::make_unique<torrent::gui::SampleBackend>();
    } else {
        backend = std::make_unique<torrent::gui::ServiceBackend>();
    }
    torrent::gui::MainWindow window(*backend);
    window.show();
    if (parser.isSet(smoke_test)) {
        QTimer::singleShot(500, &app, &QCoreApplication::quit);
    } else {
        backend->start(); // may start the background service, which would outlive the check
    }
    return QApplication::exec();
}
