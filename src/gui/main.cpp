#include "gui/main_window.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>

int main(int argc, char** argv) {
    const QApplication app(argc, argv);
    QApplication::setApplicationName("Torrent");
    QApplication::setApplicationVersion(TORRENT_APP_VERSION);

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    // Lets the build check that a finished package can really open its window.
    const QCommandLineOption smoke_test("smoke-test", "Open the window, then exit.");
    parser.addOption(smoke_test);
    parser.process(app);

    torrent::MainWindow window;
    window.show();
    if (parser.isSet(smoke_test)) {
        QTimer::singleShot(500, &app, &QCoreApplication::quit);
    }
    return QApplication::exec();
}
