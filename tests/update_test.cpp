#include "gui/main_window.h"
#include "gui/sample_backend.h"
#include "gui/settings_dialog.h"
#include "gui/update_check.h"

#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QDateTime>
#include <QDeadlineTimer>
#include <QFrame>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>

#include <functional>

using namespace torrent::gui;

namespace {

// Answers every request like GitHub, with the status and text that the test chose.
class FakeGitHub {
public:
    FakeGitHub() {
        QSettings().remove("updates");
        REQUIRE(server_.listen(QHostAddress::LocalHost));
        QObject::connect(&server_, &QTcpServer::newConnection, &server_, [this] {
            QTcpSocket* const socket = server_.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                request += socket->readAll();
                if (!request.endsWith("\r\n\r\n")) {
                    return;
                }
                ++requests;
                socket->write("HTTP/1.1 " + status +
                              "\r\nContent-Length: " + QByteArray::number(body.size()) +
                              "\r\nConnection: close\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
    }
    ~FakeGitHub() { QSettings().remove("updates"); }
    FakeGitHub(const FakeGitHub&) = delete;
    FakeGitHub& operator=(const FakeGitHub&) = delete;

    [[nodiscard]] QUrl address() const {
        return QUrl(QString("http://127.0.0.1:%1/latest").arg(server_.serverPort()));
    }
    void publish(const QByteArray& tag) { body = "{\"tag_name\": \"" + tag + "\"}"; }

    QByteArray status = "200 OK";
    QByteArray body;
    QByteArray request;
    int requests = 0;

private:
    QTcpServer server_;
};

bool wait_for(const std::function<bool()>& done) {
    const QDeadlineTimer deadline(5000);
    while (!done() && !deadline.hasExpired()) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return done();
}

struct UpdateFixture {
    FakeGitHub github;
    UpdateCheck updates{QVersionNumber(1, 2, 3), github.address()};
    QList<QVersionNumber> found;
    int up_to_date = 0;
    int failed = 0;

    UpdateFixture() {
        QObject::connect(&updates, &UpdateCheck::found, &updates,
                         [this](const QVersionNumber& version) { found << version; });
        QObject::connect(&updates, &UpdateCheck::up_to_date, &updates, [this] { ++up_to_date; });
        QObject::connect(&updates, &UpdateCheck::failed, &updates, [this] { ++failed; });
    }

    // Lets the check that start() may have begun run to its end. Asking for one afterwards joins
    // it or comes after it, so its answer means that both are done.
    void finish() {
        updates.check_now();
        const int before = up_to_date + failed + static_cast<int>(found.size());
        REQUIRE(wait_for(
            [&] { return up_to_date + failed + static_cast<int>(found.size()) > before; }));
    }
};

void set_last_check(qint64 hours_ago) {
    QSettings().setValue("updates/lastCheck",
                         QDateTime::currentSecsSinceEpoch() - (hours_ago * 3600));
}

bool has_checked() {
    return QSettings().contains("updates/lastCheck");
}

} // namespace

TEST_CASE("reads versions from release tags only") {
    CHECK(release_version("v1.2.3") == QVersionNumber(1, 2, 3));
    CHECK(release_version("1.10.0") == QVersionNumber(1, 10, 0));
    CHECK_FALSE(release_version("v1.2").has_value());
    CHECK_FALSE(release_version("v2.0.0-beta").has_value());
    CHECK_FALSE(release_version("untagged-1766a9").has_value());
    CHECK_FALSE(release_version("").has_value());
}

TEST_CASE_METHOD(UpdateFixture, "update check finds a newer version") {
    github.publish("v1.10.0"); // sorts before 1.2.3 as text
    updates.start();
    REQUIRE(wait_for([&] { return !found.isEmpty(); }));
    CHECK(found == QList{QVersionNumber(1, 10, 0)});
    CHECK(has_checked());
    CHECK(github.request.toLower().contains("user-agent: forstorrent/1.2.3\r\n"));
}

TEST_CASE_METHOD(UpdateFixture, "update check answers when there is nothing newer") {
    SECTION("same version") {
        github.publish("v1.2.3");
    }
    SECTION("older version") {
        github.publish("v1.2.2");
    }
    SECTION("nothing published yet") {
        github.status = "404 Not Found";
    }
    updates.check_now();
    REQUIRE(wait_for([&] { return up_to_date == 1; }));
    CHECK(found.isEmpty());
    CHECK(failed == 0);
}

TEST_CASE_METHOD(UpdateFixture, "update check reports a problem only to someone who asked") {
    SECTION("refused") {
        github.status = "403 Forbidden";
    }
    SECTION("unreadable") {
        github.body = "<html>";
    }
    updates.start();
    REQUIRE(wait_for([&] { return github.requests == 1; }));
    // Gives the answer time to arrive.
    const QDeadlineTimer pause(200);
    wait_for([&] { return pause.hasExpired(); });
    CHECK(failed == 0);
    CHECK_FALSE(has_checked()); // so that it tries again in an hour
    updates.check_now();
    REQUIRE(wait_for([&] { return failed == 1; }));
    CHECK(up_to_date == 0);
}

TEST_CASE_METHOD(UpdateFixture, "update check asks once a day") {
    github.publish("v1.2.3");
    int expected = 0;
    SECTION("not again within a day") {
        set_last_check(23);
    }
    SECTION("again after a day") {
        set_last_check(25);
        expected = 1;
    }
    SECTION("again when the clock was set back") {
        set_last_check(-1);
        expected = 1;
    }
    SECTION("never when it is turned off") {
        set_looks_for_updates(false);
    }
    updates.start();
    const QDeadlineTimer pause(200);
    wait_for([&] { return pause.hasExpired(); });
    CHECK(github.requests == expected);
}

TEST_CASE_METHOD(UpdateFixture, "update check remembers a version between checks") {
    set_last_check(1);
    QSettings().setValue("updates/latest", "2.0.0");
    SECTION("shows it again after a restart") {
        updates.start();
        CHECK(found == QList{QVersionNumber(2, 0, 0)});
    }
    SECTION("unless it was dismissed") {
        UpdateCheck::dismiss(QVersionNumber(2, 0, 0));
        updates.start();
        CHECK(found.isEmpty());
        github.publish("v2.0.0"); // someone who asks still gets the answer
        finish();
        CHECK(found.size() == 1);
    }
    SECTION("unless it has been installed") {
        QSettings().setValue("updates/latest", "1.2.3");
        updates.start();
        CHECK(found.isEmpty());
    }
    CHECK(github.requests <= 1);
}

TEST_CASE("window shows a new version until it is dismissed") {
    FakeGitHub github;
    SampleBackend backend;
    MainWindow window(backend);
    UpdateCheck updates(QVersionNumber(1, 2, 3), github.address());
    window.show_updates(updates);
    window.show();
    const auto* const bar = window.findChild<QFrame*>("updateBar");
    REQUIRE(bar != nullptr);
    CHECK_FALSE(bar->isVisible());

    github.publish("v9.8.7");
    updates.start();
    REQUIRE(wait_for([&] { return bar->isVisible(); }));
    CHECK(bar->findChild<QLabel*>()->text().contains("9.8.7"));

    bar->findChild<QPushButton*>("dismissUpdate")->click();
    CHECK_FALSE(bar->isVisible());
    CHECK(QSettings().value("updates/dismissed").toString() == "9.8.7");
}

TEST_CASE("window answers a check from the menu") {
    FakeGitHub github;
    github.publish("v0.0.1");
    SampleBackend backend;
    MainWindow window(backend);
    UpdateCheck updates(QVersionNumber(1, 2, 3), github.address());
    window.show_updates(updates);
    window.show();
    auto* const check = window.findChild<QAction*>("checkForUpdates");
    REQUIRE(check != nullptr);
    check->trigger();
    REQUIRE(wait_for([&] { return window.findChild<QMessageBox*>("updateBox") != nullptr; }));
    CHECK(window.findChild<QMessageBox*>("updateBox")->text().contains("no newer version"));
}

TEST_CASE("settings dialog changes whether to look for new versions") {
    Preferences preferences;
    const SettingsDialog dialog({}, preferences);
    auto* const box = dialog.findChild<QCheckBox*>("lookForUpdates");
    REQUIRE(box != nullptr);
    CHECK(box->isChecked());
    box->setChecked(false);
    CHECK_FALSE(dialog.preferences().look_for_updates);
}
