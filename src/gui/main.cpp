#include "gui/app.h"
#include "gui/icons.h"
#include "gui/language.h"
#include "gui/login_item.h"
#include "gui/main_window.h"
#include "gui/sample_backend.h"
#include "gui/service_backend.h"
#include "gui/single_instance.h"
#include "gui/theme.h"
#include "gui/update_check.h"
#include "protocol/location.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QSslSocket>
#include <QTimer>

using namespace torrent::gui;

int main(int argc, char** argv) {
    const QApplication app(argc, argv);
    // Changing this one or the organization would lose the saved preferences.
    QApplication::setApplicationName("Torrent");
    QApplication::setApplicationDisplayName("Fors Torrent");
    QApplication::setOrganizationName("Torrent");
    QApplication::setOrganizationDomain("marcfs31.github.io");
    QApplication::setApplicationVersion(TORRENT_APP_VERSION);
    QApplication::setDesktopFileName("torrent-desktop");
#ifndef Q_OS_MACOS // where the app bundle has the icon for the Dock
    QApplication::setWindowIcon(app_icon());
#endif

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument("torrents", "Magnet links, web links and .torrent files to add.",
                                 "[torrents...]");
    const QCommandLineOption hidden("hidden", "Start in the system tray, without the window.");
    parser.addOption(hidden);
    const QCommandLineOption quit("quit", "Quit the app that is already running.");
    parser.addOption(quit);
    // Lets the build check that a finished package can really open its window.
    const QCommandLineOption smoke_test("smoke-test", "Open the window, then exit.");
    parser.addOption(smoke_test);
    const QCommandLineOption demo("demo", "Show made-up torrents. Nothing is downloaded.");
    parser.addOption(demo);
    parser.process(app);

    // After the options, because their help is in English like the command line.
    apply_language(saved_language());
    apply_theme(saved_theme());
    if (parser.isSet(smoke_test)) {
        if (!QSslSocket::supportsSsl()) {
            qCritical(
                "This package cannot open secure connections, so it cannot look for updates.");
            return 1;
        }
        ServiceBackend backend; // not started, because the service would outlive the check
        MainWindow window(backend);
        window.show();
        QTimer::singleShot(500, &app, [] { QCoreApplication::exit(0); });
        return QApplication::exec();
    }
    if (parser.isSet(demo)) {
        SampleBackend backend;
        MainWindow window(backend);
        App desktop(backend, window);
        desktop.start(false);
        const int code = QApplication::exec();
        desktop.finish();
        return code;
    }

    SingleInstance instance(torrent::data_folder());
    if (parser.isSet(quit)) {
        return instance.quit_other() == SingleInstance::Outcome::failed ? 1 : 0;
    }
    QStringList sources;
    for (const QString& argument : parser.positionalArguments()) {
        sources << source_from_argument(argument);
    }
    if (const auto outcome = instance.open(sources); outcome != SingleInstance::Outcome::first) {
        return outcome == SingleInstance::Outcome::failed ? 1 : 0;
    }
    LoginItem().refresh();

    ServiceBackend backend;
    MainWindow window(backend);
    UpdateCheck updates(QVersionNumber::fromString(TORRENT_APP_VERSION));
    window.show_updates(updates);
    App desktop(backend, window);
    QObject::connect(&instance, &SingleInstance::opened, &desktop, &App::open);
    QObject::connect(&instance, &SingleInstance::quit_requested, &app, &QCoreApplication::quit);
    desktop.start(parser.isSet(hidden));
    // The tests set this, because they only talk to their own computer.
    if (!qEnvironmentVariableIsSet("TORRENT_NO_UPDATE_CHECK")) {
        updates.start();
    }
    if (!sources.isEmpty()) {
        desktop.open(sources);
    }
    const int code = QApplication::exec();
    instance.stop_listening();
    desktop.finish();
    return code;
}
