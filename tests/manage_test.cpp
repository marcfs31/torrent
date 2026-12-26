#include "protocol/json.h"
#include "seeder.h"
#include "service/database.h"

#include <catch2/catch_test_macros.hpp>

#include <QJsonDocument>
#include <QProcess>
#include <QThread>

namespace {

struct Output {
    int code = 0;
    std::string text;
    std::string errors;
};

// The command line program with its own data folder and service.
class CommandLine {
public:
    CommandLine() {
        torrent::api::Settings settings;
        settings.download_folder = QString::fromStdString(utf8(folder_.path() / "downloads"));
        settings.listen_port = free_port();
        settings.discovery = false;
        torrent::Database(utf8(folder_.path() / "torrents.db"))
            .store_setting("general",
                           QJsonDocument(torrent::api::to_json(settings)).toJson().toStdString());
    }
    ~CommandLine() { (void)run({"service", "stop"}); }
    CommandLine(const CommandLine&) = delete;
    CommandLine& operator=(const CommandLine&) = delete;

    [[nodiscard]] Output run(const QStringList& arguments) const {
        QProcess process;
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert("TORRENT_DATA_FOLDER", QString::fromStdString(utf8(folder_.path())));
        environment.remove("TORRENT_SERVICE"); // finds the one next to it
        process.setProcessEnvironment(environment);
        process.start(TORRENT_CLI, arguments);
        // Also fails if the service holds on to the output of the command that started it.
        REQUIRE(process.waitForFinished(30'000));
        return {process.exitCode(), process.readAllStandardOutput().toStdString(),
                process.readAllStandardError().toStdString()};
    }
    [[nodiscard]] std::filesystem::path downloads() const { return folder_.path() / "downloads"; }

private:
    TempFolder folder_;
};

bool has(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

} // namespace

TEST_CASE("manages torrents from the command line") {
    const std::string content = sample_data(300'000);
    const Seeder seeder(Files{{"a.bin", content}, {"b.bin", "hello"}});
    const CommandLine cli;

    CHECK(cli.run({"service", "status"}).code == 1);
    CHECK(has(cli.run({"list"}).text, "No torrents yet"));
    CHECK(cli.run({"service", "status"}).code == 0);
    CHECK(has(cli.run({"inspect", QString::fromStdString(seeder.torrent_file())}).text, "b.bin"));

    const Output added = cli.run({"add", QString::fromStdString(seeder.torrent_file()), "--files",
                                  "0", "--peer", QString::fromStdString(seeder.address())});
    INFO(added.errors);
    REQUIRE(added.code == 0);
    CHECK(has(added.text, "Added sample"));

    torrent::api::Torrent torrent;
    for (int tries = 0; tries < 300 && !torrent.finished; ++tries) {
        QThread::msleep(100);
        const auto json =
            QJsonDocument::fromJson(QByteArray::fromStdString(cli.run({"list", "--json"}).text));
        REQUIRE(json.array().size() == 1);
        torrent = torrent::api::parse<torrent::api::Torrent>(json.array().first().toObject());
    }
    REQUIRE(torrent.finished);
    const QString id = torrent.id.left(6);

    CHECK(has(cli.run({"pause", id}).text, "Paused sample"));
    CHECK(has(cli.run({"list"}).text, "done, paused"));
    CHECK(has(cli.run({"show", id}).text, torrent.id.toStdString()));
    CHECK(cli.run({"resume", "--all"}).code == 0);
    CHECK(cli.run({"files", id, "--all"}).code == 0);
    CHECK(cli.run({"files", id, "--only", "9"}).code == 1);
    CHECK(cli.run({"peers", id}).code == 0);

    CHECK(cli.run({"remove", "ffffffff"}).code == 1);
    CHECK(cli.run({"remove"}).code == 1);
    CHECK(cli.run({"remove", id, "--delete-files"}).code == 0);
    CHECK_FALSE(std::filesystem::exists(cli.downloads() / "sample"));
    CHECK(has(cli.run({"list"}).text, "No torrents yet"));
}

TEST_CASE("changes settings from the command line") {
    const CommandLine cli;
    CHECK(has(cli.run({"settings", "--upload-limit", "1.5M"}).text, "1.5 MiB/s"));
    CHECK(cli.run({"settings", "--upload-limit", "fast"}).code == 1);
    CHECK(has(cli.run({"settings", "--json"}).text, "1572864"));
    CHECK(cli.run({"service", "stop"}).code == 0);
    CHECK(cli.run({"service", "status"}).code == 1);
}
