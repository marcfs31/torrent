#include "protocol/json.h"
#include "seeder.h"
#include "service/database.h"
#include "website.h"

#include <catch2/catch_test_macros.hpp>

#include <QJsonDocument>
#include <QProcess>
#include <QThread>

#include <fstream>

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

    void set_variable(const QString& name, const std::filesystem::path& value) {
        environment_.insert(name, QString::fromStdString(utf8(value)));
    }

    [[nodiscard]] Output run(const QStringList& arguments) const {
        QProcess process;
        auto environment = environment_;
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
    QProcessEnvironment environment_ = QProcessEnvironment::systemEnvironment();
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

TEST_CASE("the service starts when the system's OpenSSL settings are for another version") {
    const TempFolder folder;
    const std::filesystem::path config = folder.path() / "openssl.cnf";
    std::ofstream(config) << "openssl_conf = start\nconfig_diagnostics = 1\n"
                             "[start]\nalg_section = algorithms\n"
                             "[algorithms]\nno-such-option = yes\n";
    CommandLine cli;
    cli.set_variable("OPENSSL_CONF", config);
    const Output started = cli.run({"service", "start"});
    INFO(started.errors);
    CHECK(started.code == 0);
}

TEST_CASE("the command line accepts web links") {
    const std::string content = sample_data(300'000);
    const Seeder seeder(Files{{"a.bin", content}});
    const Website site(
        {{"/a.torrent", {QByteArray::fromStdString(read_file(seeder.torrent_file()))}},
         {"/moved", {"", "302 Found", QByteArray::fromStdString(seeder.magnet())}}});
    const CommandLine cli;
    CHECK(has(cli.run({"inspect", site.link("/a.torrent")}).text, "a.bin"));
    CHECK(has(cli.run({"add", site.link("/a.torrent"), "--paused"}).text, "Added sample"));
    const Output missing = cli.run({"add", site.link("/missing")});
    CHECK(missing.code == 1);
    CHECK(has(missing.errors, "error 404"));

    for (const char* const path : {"/a.torrent", "/moved"}) {
        const TempFolder folder;
        const Output got = cli.run({"get", site.link(path), "--no-discovery", "--peer",
                                    QString::fromStdString(seeder.address()), "-o",
                                    QString::fromStdString(utf8(folder.path()))});
        INFO(got.errors);
        CHECK(got.code == 0);
        CHECK((read_file(folder.path() / "sample" / "a.bin") == content));
    }
    CHECK(cli.run({"get", site.link("/missing")}).code == 1);
}

TEST_CASE("completes from the command line") {
    const Seeder seeder(Files{{"a.bin", "hello"}});
    const CommandLine cli;
    CHECK(has(cli.run({"completion", "bash"}).text, "__complete"));
    CHECK(cli.run({"completion", "other"}).code != 0);
    CHECK(has(cli.run({"__complete", "=ins"}).text, "inspect"));
    // Does not start the service.
    CHECK(cli.run({"__complete", "=", "show"}).text.empty());
    CHECK(cli.run({"service", "status"}).code == 1);
    REQUIRE(cli.run({"add", QString::fromStdString(seeder.torrent_file())}).code == 0);
    CHECK(has(cli.run({"__complete", "=", "show"}).text, "\tsample"));
}

TEST_CASE("changes settings from the command line") {
    const CommandLine cli;
    CHECK(has(cli.run({"settings", "--upload-limit", "1.5M"}).text, "1.5 MiB/s"));
    CHECK(cli.run({"settings", "--upload-limit", "fast"}).code == 1);
    CHECK(has(cli.run({"settings", "--json"}).text, "1572864"));
    CHECK(cli.run({"service", "stop"}).code == 0);
    CHECK(cli.run({"service", "status"}).code == 1);
}

TEST_CASE("changes the rules from the command line") {
    const Seeder first(Files{{"a.bin", sample_data(100'000)}});
    const Seeder second(Files{{"b.bin", sample_data(100'001)}});
    const CommandLine cli;

    const Output changed = cli.run({"settings", "--max-downloads", "1", "--seed-ratio", "1.5",
                                    "--seed-time", "2d", "--watch-folder", "none"});
    CHECK(has(changed.text, "1.5"));
    CHECK(has(changed.text, "2 d"));
    CHECK(cli.run({"settings", "--max-downloads", "-1"}).code != 0);

    CHECK(has(cli.run({"queue"}).text, "Nothing is left"));
    for (const Seeder* const seeder : {&first, &second}) {
        REQUIRE(cli.run({"add", QString::fromStdString(seeder->torrent_file())}).code == 0);
    }
    const auto ids = [&] {
        const auto queue =
            QJsonDocument::fromJson(QByteArray::fromStdString(cli.run({"queue", "--json"}).text));
        QStringList result;
        for (const auto& torrent : queue.array()) {
            result.append(torrent.toObject().value("id").toString());
        }
        return result;
    };
    const QStringList before = ids();
    REQUIRE(before.size() == 2);
    CHECK(has(cli.run({"queue", before[1], "top"}).text, "place 1"));
    CHECK(ids() == QStringList{before[1], before[0]});
    CHECK(cli.run({"queue", before[1], "down"}).code == 0);
    CHECK(ids() == before);
    CHECK(cli.run({"queue", before[1], "sideways"}).code == 1);
    CHECK(cli.run({"queue", before[1]}).code != 0);

    CHECK(has(cli.run({"limits", before[0]}).text, "as in"));
    const Output own = cli.run({"limits", before[0], "--upload-limit", "2M", "--seed-time", "90m"});
    CHECK(has(own.text, "2.0 MiB/s"));
    CHECK(has(own.text, "1.5")); // the ratio from the settings
    CHECK(has(own.text, "90 min"));
    CHECK(has(cli.run({"limits", before[0], "--seed-default"}).text, "as in"));

    CHECK(has(cli.run({"schedule"}).text, "empty"));
    CHECK(cli.run({"schedule", "add", "--from", "09:00", "--to", "17:00"}).code == 1);
    CHECK(has(cli.run({"schedule", "add", "--days", "mon-fri", "--from", "09:00", "--to", "17:00",
                       "--download-limit", "500K"})
                  .text,
              "09:00 - 17:00"));
    CHECK(cli.run({"schedule", "add", "--from", "00:00", "--to", "24:00", "--pause"}).code == 0);
    CHECK(has(cli.run({"schedule"}).text, "pause everything"));
    CHECK(cli.run({"schedule", "remove", "3"}).code == 1);
    CHECK(cli.run({"schedule", "remove", "1"}).code == 0);
    CHECK(has(cli.run({"list"}).text, "The schedule has paused"));
}
