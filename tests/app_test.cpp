#include "client/client.h"
#include "gui/add_dialog.h"
#include "gui/app.h"
#include "gui/login_item.h"
#include "gui/main_window.h"
#include "gui/notices.h"
#include "gui/sample_backend.h"
#include "gui/single_instance.h"
#include "offline_settings.h"

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QDeadlineTimer>
#include <QDir>
#include <QLineEdit>
#include <QProcess>
#include <QSettings>
#include <QTemporaryDir>
#include <QThread>
#include <QUrl>

#include <functional>
#include <memory>

using namespace torrent::gui;

namespace {

const QString magnet = "magnet:?xt=urn:btih:0123456789012345678901234567890123456789&dn=Sample";

bool wait_for(const std::function<bool()>& done) {
    const QDeadlineTimer deadline(30'000);
    while (!done() && !deadline.hasExpired()) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return done();
}

Torrent make_torrent(const QString& id, State state, bool finished = false) {
    Torrent torrent;
    torrent.id = id;
    torrent.name = id;
    torrent.state = state;
    torrent.finished = finished;
    return torrent;
}

// Runs the real desktop app and service, in a data folder of their own.
struct Programs {
    QTemporaryDir folder;
    QProcess app;

    void start(QProcess& process, const QStringList& arguments) const {
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert("TORRENT_DATA_FOLDER", folder.path());
        environment.insert("XDG_CONFIG_HOME", folder.path()); // not the person's own settings
        environment.insert("TORRENT_NO_UPDATE_CHECK", "1");
        process.setProcessEnvironment(environment);
        process.start(TORRENT_DESKTOP, arguments);
        REQUIRE(process.waitForStarted());
    }
    [[nodiscard]] int run(const QStringList& arguments) const {
        QProcess process;
        start(process, arguments);
        REQUIRE(wait_for([&] { return process.state() == QProcess::NotRunning; }));
        return process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1;
    }
    [[nodiscard]] bool service_runs() const {
        torrent::Client client({.start_service = false, .data_folder = folder.path()}, nullptr);
        bool answered = false;
        QObject::connect(&client, &torrent::Client::connected, &client, [&] { answered = true; });
        QObject::connect(&client, &torrent::Client::disconnected, &client,
                         [&] { answered = true; });
        client.open();
        REQUIRE(wait_for([&] { return answered; }));
        return client.is_connected();
    }
};

} // namespace

TEST_CASE("notices report what changed, and only once") {
    Notices notices;
    // What was already so when the app started is not news.
    auto news =
        notices.update({make_torrent("a", State::downloading),
                        make_torrent("b", State::seeding, true), make_torrent("c", State::failed)});
    CHECK(news.finished.isEmpty());
    CHECK(news.failed.isEmpty());

    news = notices.update({make_torrent("a", State::seeding, true),
                           make_torrent("b", State::failed), make_torrent("c", State::failed)});
    CHECK(news.finished == QStringList{"a"});
    CHECK(news.failed == QStringList{"b"});

    news = notices.update({make_torrent("a", State::seeding, true),
                           make_torrent("b", State::failed), make_torrent("c", State::failed)});
    CHECK(news.finished.isEmpty());
    CHECK(news.failed.isEmpty());
}

TEST_CASE("notices follow a download through a pause and a check") {
    Notices notices;
    notices.update({make_torrent("a", State::downloading)});
    notices.update({make_torrent("a", State::paused)});
    notices.update({make_torrent("a", State::checking)});
    CHECK(notices.update({make_torrent("a", State::seeding, true)}).finished.size() == 1);
    // Checking a complete torrent again does not finish it again.
    notices.update({make_torrent("a", State::checking)});
    CHECK(notices.update({make_torrent("a", State::seeding, true)}).finished.isEmpty());
}

TEST_CASE("notices do not report a torrent that was missing") {
    Notices notices;
    notices.update({make_torrent("a", State::downloading)});
    notices.update({}); // the connection was lost
    CHECK(notices.update({make_torrent("a", State::failed)}).failed.isEmpty());
    CHECK(notices.update({make_torrent("a", State::seeding, true)}).finished.isEmpty());
}

TEST_CASE("program arguments can be links, files or file addresses") {
    CHECK(source_from_argument(magnet) == magnet);
    CHECK(source_from_argument("a b.torrent") == QDir::current().absoluteFilePath("a b.torrent"));
    const QString path = QDir::temp().absoluteFilePath("a b.torrent");
    CHECK(source_from_argument(path) == path);
    CHECK(source_from_argument(QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded)) == path);
}

TEST_CASE("login item can be turned on, moved and turned off") {
#ifdef Q_OS_WIN
    const QString location = "HKEY_CURRENT_USER\\Software\\torrent-tests\\Run";
    const auto note = [&] {
        return QSettings(location, QSettings::NativeFormat).value("Torrent").toString();
    };
    const QString expected = R"("C:\new folder\app" --hidden)";
#else
    const QTemporaryDir folder;
    const QString location = folder.path() + "/not made yet";
    const auto note = [&] {
        const QStringList names = QDir(location).entryList(QDir::Files);
        REQUIRE(names.size() == 1);
        QFile file(location + "/" + names.first());
        REQUIRE(file.open(QIODevice::ReadOnly));
        return QString::fromUtf8(file.readAll());
    };
    const QString expected = "C:/new folder/app";
#endif
    LoginItem old(location, "C:/old/app");
    CHECK_FALSE(old.is_enabled());
    REQUIRE(old.set_enabled(true));
    CHECK(old.is_enabled());

    LoginItem moved(location, "C:/new folder/app");
    moved.refresh();
    CHECK(note().contains(expected));
    CHECK(note().contains("--hidden"));
    REQUIRE(moved.set_enabled(false));
    CHECK_FALSE(moved.is_enabled());
    moved.refresh();
    CHECK_FALSE(moved.is_enabled());
}

#ifdef Q_OS_LINUX
TEST_CASE("login item quotes the program, and respects a desktop that turned it off") {
    const QTemporaryDir folder;
    LoginItem item(folder.path(), R"(/a%b/$c"d\e)");
    REQUIRE(item.set_enabled(true));
    QFile file(folder.path() + "/torrent-desktop.desktop");
    REQUIRE(file.open(QIODevice::ReadWrite));
    const QByteArray content = file.readAll();
    CHECK(content.contains(R"(Exec="/a%%b/\\$c\\"d\\\\e" --hidden)"));
    file.write("X-GNOME-Autostart-enabled=false\n");
    file.close();
    CHECK_FALSE(item.is_enabled());
}

TEST_CASE("login item starts the AppImage instead of the program inside it") {
    const QString program = QCoreApplication::applicationFilePath();
    CHECK(program_to_start() == program);
    qputenv("APPIMAGE", "/apps/torrent.AppImage");
    qputenv("APPDIR", "/tmp/.mount_other");
    CHECK(program_to_start() == program);
    qputenv("APPDIR", QCoreApplication::applicationDirPath().toUtf8());
    CHECK(program_to_start() == "/apps/torrent.AppImage");
    qunsetenv("APPIMAGE");
    qunsetenv("APPDIR");
}
#endif

TEST_CASE("window opens the add dialog for one source after the other, once it is connected") {
    SampleBackend backend;
    MainWindow window(backend);
    const auto shown = [&] {
        const auto* const dialog = window.findChild<AddDialog*>();
        return dialog != nullptr ? dialog->findChild<QLineEdit*>("source")->text() : QString();
    };
    window.open_source(magnet);
    window.open_source("/second.torrent");
    CHECK(shown().isEmpty());
    backend.set_connected(true);
    CHECK(shown() == magnet);
    CHECK(window.findChildren<AddDialog*>().size() == 1);
    window.findChild<AddDialog*>()->reject();
    CHECK(wait_for([&] { return shown() == "/second.torrent"; }));
}

TEST_CASE("a second copy hands over to the first") {
    const QTemporaryDir folder;
    SingleInstance first(folder.path());
    REQUIRE(first.open({}) == SingleInstance::Outcome::first);
    QStringList opened;
    QObject::connect(&first, &SingleInstance::opened, &first,
                     [&](const QStringList& sources) { opened = sources; });

    // In another thread, because handing over waits for the first copy to answer.
    auto outcome = SingleInstance::Outcome::failed;
    const std::unique_ptr<QThread> second(QThread::create(
        [&] { outcome = SingleInstance(folder.path()).open({magnet, "/x.torrent"}); }));
    second->start();
    REQUIRE(wait_for([&] { return second->isFinished(); }));
    CHECK(outcome == SingleInstance::Outcome::handed_over);
    CHECK(opened == QStringList{magnet, "/x.torrent"});
}

TEST_CASE("quitting from another copy stops the app and the service") {
    Programs programs;
    store_offline_settings(programs.folder.path(), programs.folder.path());
    CHECK(programs.run({"--quit"}) == 0); // nothing runs yet
    programs.start(programs.app, {"--hidden"});
    REQUIRE(wait_for([&] { return programs.service_runs(); }));
    CHECK(programs.run({magnet}) == 0);
    CHECK(programs.app.state() == QProcess::Running);
    CHECK(programs.run({"--quit"}) == 0);
    CHECK(wait_for([&] { return programs.app.state() == QProcess::NotRunning; }));
    CHECK(programs.app.exitCode() == 0);
    CHECK_FALSE(programs.service_runs());
}

TEST_CASE("app stops the service unless only the window was closed") {
    SampleBackend backend;
    bool stopped = false;
    QObject::connect(&backend, &Backend::stopped, &backend, [&] { stopped = true; });
    MainWindow window(backend);
    App app(backend, window);
    app.start(false);
    SECTION("quit") {
        app.finish();
        CHECK(stopped);
    }
    SECTION("closed, with no tray to stay in") {
        QSettings().setValue("keep_in_tray", false);
        window.close();
        app.finish();
        CHECK_FALSE(stopped);
        QSettings().remove("keep_in_tray");
    }
}
