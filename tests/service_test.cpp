#include "cli/connection.h"
#include "protocol/json.h"
#include "protocol/location.h"
#include "seeder.h"
#include "service/database.h"
#include "website.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <QElapsedTimer>
#include <QJsonDocument>
#include <QLocalSocket>

#include <functional>
#include <optional>

#ifdef _WIN32
#include <windows.h>
#else
#include <csignal>
#endif

using torrent::Client;
using torrent::api::Done;
using torrent::api::State;
using torrent::api::Torrent;
using torrent::cli::Connection;

namespace {

QString qt(const std::filesystem::path& path) {
    return QString::fromStdString(utf8(path));
}

void wait_until(const std::function<bool()>& reached) {
    QElapsedTimer waited;
    waited.start();
    while (!reached()) {
        if (waited.elapsed() > 60'000) {
            FAIL("Timed out");
        }
        QEventLoop loop;
        QTimer::singleShot(20, &loop, &QEventLoop::quit);
        loop.exec();
    }
}

// A data folder with its own service, which only uses this computer's network.
class TestService {
public:
    TestService() {
        std::filesystem::create_directories(downloads());
        torrent::Database database(utf8(folder_.path() / "torrents.db"));
        torrent::api::Settings settings;
        settings.download_folder = qt(downloads());
        settings.listen_port = free_port();
        settings.discovery = false;
        database.store_setting(
            "general", QJsonDocument(torrent::api::to_json(settings)).toJson().toStdString());
    }
    ~TestService() {
        Client client({.start_service = false, .data_folder = data_folder()}, nullptr);
        if (Connection::try_open(client)) {
            stop(client);
        }
    }
    TestService(const TestService&) = delete;
    TestService& operator=(const TestService&) = delete;

    [[nodiscard]] Client::Options options() const { return {.data_folder = data_folder()}; }
    [[nodiscard]] QString data_folder() const { return qt(folder_.path()); }
    [[nodiscard]] std::filesystem::path downloads() const { return folder_.path() / "downloads"; }

    static void stop(Client& client) {
        bool stopped = false;
        client.shut_down(&client, [&](const auto&) { stopped = true; });
        wait_until([&] { return stopped; });
    }

private:
    TempFolder folder_;
};

torrent::api::AddRequest request_for(const Seeder& seeder, bool use_magnet = false) {
    torrent::api::AddRequest request;
    request.source = QString::fromStdString(use_magnet ? seeder.magnet() : seeder.torrent_file());
    request.peers = {QString::fromStdString(seeder.address())};
    return request;
}

Torrent add(Connection& connection, const torrent::api::AddRequest& request) {
    return connection.wait<Torrent>(
        [&](auto reply) { connection.client().add(request, &connection.client(), reply); });
}

QList<Torrent> list(Connection& connection) {
    return connection.wait<QList<Torrent>>(
        [&](auto reply) { connection.client().list(&connection.client(), reply); });
}

void wait_finished(Connection& connection) {
    wait_until([&] {
        const auto torrents = list(connection);
        return torrents.size() == 1 && torrents[0].finished;
    });
}

// A finished torrent can still be on its way to the disk.
void wait_for_file(const std::filesystem::path& path, const std::string& content) {
    wait_until([&] { return read_file(path) == content; });
}

void kill_process(qint64 pid) {
#ifdef _WIN32
    HANDLE process = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, static_cast<DWORD>(pid));
    REQUIRE(process != nullptr);
    TerminateProcess(process, 1);
    WaitForSingleObject(process, 10'000);
    CloseHandle(process);
#else
    REQUIRE(kill(static_cast<pid_t>(pid), SIGKILL) == 0);
#endif
}

} // namespace

TEST_CASE("one client sees what another one adds") {
    const std::string content = sample_data(300'000);
    const Seeder seeder(Files{{"file.bin", content}});
    const TestService service;
    Connection watcher(service.options());
    Connection other(service.options());
    CHECK(watcher.client().service().pid == other.client().service().pid);

    bool started = false;
    QList<Torrent> first;
    Torrent latest;
    QStringList removed;
    QObject::connect(&watcher.client(), &Client::torrents_reset, &watcher.client(),
                     [&](const auto& torrents) {
                         first = torrents;
                         started = true;
                     });
    QObject::connect(&watcher.client(), &Client::torrents_changed, &watcher.client(),
                     [&](const auto& torrents) { latest = torrents.last(); });
    QObject::connect(&watcher.client(), &Client::torrents_removed, &watcher.client(),
                     [&](const auto& ids) { removed = ids; });
    watcher.client().subscribe();
    wait_until([&] { return started; });
    CHECK(first.isEmpty());

    const Torrent added = add(other, request_for(seeder));
    CHECK(added.name == "sample");
    wait_until([&] { return latest.finished; });
    CHECK(latest.id == added.id);
    CHECK(latest.state == State::seeding);
    CHECK(latest.done_bytes == 300'000);

    other.wait<Done>(
        [&](auto reply) { other.client().remove({added.id}, true, &other.client(), reply); });
    wait_until([&] { return !removed.isEmpty(); });
    CHECK(removed == QStringList{added.id});
    CHECK_FALSE(std::filesystem::exists(service.downloads() / "sample"));
}

TEST_CASE("torrents are still there after a restart") {
    const std::string content = sample_data(300'000);
    const Seeder seeder(Files{{"file.bin", content}, {"other.bin", content}});
    const bool crash = GENERATE(false, true);
    const bool paused = GENERATE(false, true);
    const TestService service;
    Torrent added;
    {
        Connection connection(service.options());
        auto request = request_for(seeder);
        request.paused = paused;
        request.wanted_files = {0};
        added = add(connection, request);
        if (!paused) {
            wait_finished(connection);
        }
        bool gone = false;
        QObject::connect(&connection.client(), &Client::disconnected, &connection.client(),
                         [&] { gone = true; });
        if (crash) {
            kill_process(connection.client().service().pid);
        } else {
            TestService::stop(connection.client());
        }
        wait_until([&] { return gone; });
    }
    Connection connection(service.options());
    const auto torrents = list(connection);
    REQUIRE(torrents.size() == 1);
    CHECK(torrents[0].id == added.id);
    CHECK(torrents[0].name == "sample");
    CHECK(torrents[0].added_at == added.added_at);
    if (paused) {
        CHECK(torrents[0].state == State::paused);
        CHECK_FALSE(torrents[0].finished);
    } else {
        wait_finished(connection);
        wait_for_file(service.downloads() / "sample" / "file.bin", content);
    }
    const auto files = connection.wait<QList<torrent::api::File>>(
        [&](auto reply) { connection.client().files(added.id, &connection.client(), reply); });
    REQUIRE(files.size() == 2);
    CHECK(files[0].wanted);
    CHECK_FALSE(files[1].wanted);
}

TEST_CASE("a preview shows the files and adds nothing") {
    const Seeder seeder(Files{{"a.bin", "hello"}, {"b.bin", "world!"}});
    const bool use_magnet = GENERATE(true, false);
    const TestService service;
    Connection connection(service.options());
    const auto request = request_for(seeder, use_magnet);

    const auto preview = [&] {
        return connection.wait<torrent::api::Preview>([&](auto reply) {
            connection.client().preview(request.source, request.peers, &connection.client(), reply);
        });
    };
    const auto before = preview();
    CHECK(before.name == "sample");
    CHECK(before.total_bytes == 11);
    REQUIRE(before.files.size() == 2);
    CHECK(before.files[1].path == "sample/b.bin");
    CHECK_FALSE(before.already_added);
    CHECK(list(connection).isEmpty());
    CHECK(std::filesystem::is_empty(service.downloads()));

    auto chosen = request;
    chosen.wanted_files = {99};
    CHECK_THROWS(add(connection, chosen));
    chosen.wanted_files = {before.files[1].index};
    // The details came with the preview, so this knows them at once.
    CHECK(add(connection, chosen).name == "sample");
    wait_finished(connection);
    wait_for_file(service.downloads() / "sample" / "b.bin", "world!");
    CHECK_FALSE(std::filesystem::exists(service.downloads() / "sample" / "a.bin"));
    CHECK(preview().already_added);
}

TEST_CASE("a web link gives the files that its preview showed") {
    const Seeder seeder(Files{{"a.bin", "hello"}, {"b.bin", "world!"}});
    const auto file = QByteArray::fromStdString(read_file(seeder.torrent_file()));
    const Website site({{"/a.torrent", {file}}});
    const TestService service;
    Connection connection(service.options());
    auto request = request_for(seeder);
    request.source = site.link("/a.torrent");

    const auto preview = [&](const QString& source) {
        return connection.wait<torrent::api::Preview>([&](auto reply) {
            connection.client().preview(source, {}, &connection.client(), reply);
        });
    };
    const auto before = preview(request.source);
    CHECK(before.name == "sample");
    REQUIRE(before.files.size() == 2);
    CHECK(list(connection).isEmpty());
    CHECK_THROWS(preview(site.link("/missing")));
    CHECK(site.requests() == 2);

    request.wanted_files = {before.files[1].index};
    CHECK(add(connection, request).name == "sample");
    CHECK(site.requests() == 2); // it still had the file
    wait_finished(connection);
    CHECK_FALSE(std::filesystem::exists(service.downloads() / "sample" / "a.bin"));

    CHECK_THROWS(add(connection, request)); // already in the list
    CHECK(site.requests() == 3);
}

TEST_CASE("a web link that does not answer can be cancelled") {
    Website::Page page;
    page.silent = true;
    const Website site({{"/slow", page}});
    const TestService service;
    Connection connection(service.options());
    std::optional<torrent::api::Error::Code> code;
    const auto id =
        connection.client().preview(site.link("/slow"), {}, &connection.client(),
                                    [&](const auto& result) { code = result.error().code; });
    wait_until([&] { return site.requests() == 1; });
    CHECK(list(connection).isEmpty()); // others do not have to wait for it
    connection.client().cancel(id);
    wait_until([&] { return code.has_value(); });
    CHECK(code == torrent::api::Error::Code::cancelled);

    // Stopping does not wait for it either.
    code.reset();
    connection.client().preview(site.link("/slow"), {}, &connection.client(),
                                [&](const auto& result) { code = result.error().code; });
    wait_until([&] { return site.requests() == 2; });
    TestService::stop(connection.client());
    wait_until([&] { return code.has_value(); });
}

TEST_CASE("a preview that finds nobody can be cancelled") {
    const TestService service;
    Connection connection(service.options());
    std::optional<torrent::api::Error::Code> code;
    const auto id = connection.client().preview(
        "magnet:?xt=urn:btih:0123456789012345678901234567890123456789", {}, &connection.client(),
        [&](const auto& result) { code = result.error().code; });
    CHECK(list(connection).isEmpty());
    connection.client().cancel(id);
    wait_until([&] { return code.has_value(); });
    CHECK(code == torrent::api::Error::Code::cancelled);
}

TEST_CASE("a request about an unknown torrent changes nothing") {
    const Seeder seeder(Files{{"file.bin", "hello"}});
    const TestService service;
    Connection connection(service.options());
    const Torrent added = add(connection, request_for(seeder));
    std::optional<torrent::api::Error::Code> code;
    connection.client().remove({added.id, "nonsense"}, true, &connection.client(),
                               [&](const auto& result) { code = result.error().code; });
    wait_until([&] { return code.has_value(); });
    CHECK(code == torrent::api::Error::Code::not_found);
    CHECK(list(connection).size() == 1);
    CHECK_THROWS(add(connection, request_for(seeder, true)));
}

TEST_CASE("settings are checked, shared and kept") {
    const TestService service;
    {
        Connection connection(service.options());
        Connection other(service.options());
        torrent::api::Settings seen;
        QObject::connect(&other.client(), &Client::settings_changed, &other.client(),
                         [&](const auto& settings) { seen = settings; });
        other.client().subscribe();
        list(other); // answered after the subscription

        auto settings = connection.wait<torrent::api::Settings>(
            [&](auto reply) { connection.client().settings(&connection.client(), reply); });
        const auto change = [&] {
            return connection.wait<torrent::api::Settings>([&](auto reply) {
                connection.client().set_settings(settings, &connection.client(), reply);
            });
        };
        settings.upload_limit = 5000;
        CHECK(change() == settings);
        wait_until([&] { return seen.upload_limit == 5000; });
        CHECK(seen == settings);

        settings.download_folder = "relative";
        CHECK_THROWS(change());
        settings.download_folder = seen.download_folder;
        settings.listen_port = 70'000;
        CHECK_THROWS(change());
        TestService::stop(connection.client());
    }
    Connection connection(service.options());
    const auto kept = connection.wait<torrent::api::Settings>(
        [&](auto reply) { connection.client().settings(&connection.client(), reply); });
    CHECK(kept.upload_limit == 5000);
    CHECK_FALSE(kept.discovery);
}

TEST_CASE("the service survives bad messages") {
    const TestService service;
    Connection connection(service.options());
    const auto exchange = [&](const QByteArray& message) {
        QLocalSocket socket;
        QByteArray received;
        bool gone = false;
        QObject::connect(&socket, &QLocalSocket::readyRead, &socket,
                         [&] { received += socket.readAll(); });
        QObject::connect(&socket, &QLocalSocket::disconnected, &socket, [&] { gone = true; });
        socket.connectToServer(torrent::socket_name(service.data_folder()));
        wait_until([&] { return socket.state() == QLocalSocket::ConnectedState; });
        socket.write(message);
        wait_until([&] { return gone || received.count('\n') == message.count('\n'); });
        return received;
    };
    CHECK(exchange("nonsense\n").isEmpty());
    CHECK(exchange("[1, 2]\n").isEmpty());
    CHECK(exchange(R"({"id": 1, "method": "list"})"
                   "\n")
              .contains("bad_request"));
    CHECK(exchange(R"({"id": 1, "method": "hello", "params": {"protocol": "one"}})"
                   "\n")
              .contains("bad_request"));
    CHECK(exchange(R"({"id": 1, "method": "hello", "params": {"protocol": 99}})"
                   "\n"
                   R"({"id": 2, "method": "list"})"
                   "\n")
              .contains("different versions"));
    CHECK(exchange(R"({"id": 1, "method": "hello", "params": {"protocol": 1}})"
                   "\n"
                   R"({"id": 2, "method": "add", "params": {"source": "a.torrent"}})"
                   "\n")
              .contains("full path"));
    CHECK(list(connection).isEmpty());
}

TEST_CASE("losing the service ends open requests") {
    const TestService service;
    Connection connection(service.options());
    std::optional<torrent::api::Error::Code> code;
    bool gone = false;
    QObject::connect(&connection.client(), &Client::disconnected, &connection.client(),
                     [&] { gone = true; });
    connection.client().preview("magnet:?xt=urn:btih:0123456789012345678901234567890123456789", {},
                                &connection.client(),
                                [&](const auto& result) { code = result.error().code; });
    list(connection);
    kill_process(connection.client().service().pid);
    wait_until([&] { return gone; });
    CHECK(code == torrent::api::Error::Code::disconnected);
    CHECK_FALSE(connection.client().is_connected());

    connection.client().open(); // starts it again
    wait_until([&] { return connection.client().is_connected(); });
    CHECK(list(connection).isEmpty());
}

namespace {

torrent::api::Settings settings_of(Connection& connection) {
    return connection.wait<torrent::api::Settings>(
        [&](auto reply) { connection.client().settings(&connection.client(), reply); });
}

void change_settings(Connection& connection, const torrent::api::Settings& settings) {
    const auto changed = connection.wait<torrent::api::Settings>([&](auto reply) {
        connection.client().set_settings(settings, &connection.client(), reply);
    });
    CHECK(changed == settings);
}

torrent::api::RulesStatus rules_status(Connection& connection) {
    return connection.wait<torrent::api::RulesStatus>(
        [&](auto reply) { connection.client().rules_status(&connection.client(), reply); });
}

torrent::api::TorrentLimits limits_of(Connection& connection, const QString& id) {
    return connection.wait<torrent::api::TorrentLimits>(
        [&](auto reply) { connection.client().torrent_limits(id, &connection.client(), reply); });
}

torrent::api::ScheduleEntry always() {
    torrent::api::ScheduleEntry entry;
    entry.days = {0, 1, 2, 3, 4, 5, 6};
    entry.end = 24 * 60;
    return entry;
}

QStringList queue_of(Connection& connection) {
    QMap<int, QString> places;
    for (const Torrent& torrent : list(connection)) {
        places.insert(torrent.queue_position, torrent.id);
    }
    return places.values();
}

} // namespace

TEST_CASE("the queue keeps its order after a restart") {
    const TestService service;
    QStringList ids;
    {
        Connection connection(service.options());
        for (const int size : {100'000, 100'001, 100'002}) {
            const Seeder seeder(Files{{"file.bin", sample_data(static_cast<std::size_t>(size))}});
            auto request = request_for(seeder);
            request.peers.clear();
            ids.append(add(connection, request).id);
        }
        CHECK(queue_of(connection) == ids);
        connection.wait<Done>([&](auto reply) {
            connection.client().move_in_queue(ids[2], 0, &connection.client(), reply);
        });
        ids.move(2, 0);
        CHECK(queue_of(connection) == ids);
        auto settings = settings_of(connection);
        settings.max_active_downloads = 1;
        change_settings(connection, settings);
        TestService::stop(connection.client());
    }
    Connection connection(service.options());
    CHECK(queue_of(connection) == ids);
    wait_until([&] {
        int queued = 0;
        for (const Torrent& torrent : list(connection)) {
            queued += torrent.state == State::queued ? 1 : 0;
        }
        return queued == 2;
    });
    for (const Torrent& torrent : list(connection)) {
        CHECK((torrent.state == State::queued) == (torrent.id != ids[0]));
    }
}

TEST_CASE("the schedule holds back transfers") {
    const Seeder seeder(Files{{"file.bin", sample_data(300'000)}});
    const TestService service;
    Connection connection(service.options());
    std::optional<torrent::api::RulesStatus> seen;
    QObject::connect(&connection.client(), &Client::rules_status_changed, &connection.client(),
                     [&](const auto& status) { seen = status; });
    connection.client().subscribe();

    auto settings = settings_of(connection);
    settings.download_limit = 1'000'000;
    settings.schedule = {always()};
    settings.schedule[0].pause = true;
    change_settings(connection, settings);
    CHECK(rules_status(connection).paused);
    wait_until([&] { return seen && seen->paused; });

    add(connection, request_for(seeder));
    QEventLoop loop;
    QTimer::singleShot(1500, &loop, &QEventLoop::quit);
    loop.exec();
    CHECK(list(connection)[0].done_bytes == 0);

    settings.schedule[0].pause = false;
    settings.schedule[0].upload_limit = 5000;
    change_settings(connection, settings);
    CHECK(rules_status(connection) == torrent::api::RulesStatus{false, 0, 5000, {}});
    wait_finished(connection);

    settings.schedule[0].days = {7};
    CHECK_THROWS(change_settings(connection, settings));
    settings.schedule.clear();
    change_settings(connection, settings);
    CHECK(rules_status(connection).download_limit == 1'000'000);
}

TEST_CASE("a torrent stops at its own seeding limit, once") {
    const Seeder seeder(Files{{"file.bin", sample_data(300'000)}});
    const TestService service;
    torrent::api::TorrentLimits limits;
    limits.upload_limit = 9000;
    limits.seeding = torrent::api::SeedingLimits{{}, 0};
    QString id;
    const auto resume = [&](Connection& connection) {
        connection.wait<Done>(
            [&](auto reply) { connection.client().resume({id}, &connection.client(), reply); });
    };
    {
        Connection connection(service.options());
        id = add(connection, request_for(seeder)).id;
        wait_finished(connection);
        CHECK(list(connection)[0].state == State::seeding);
        CHECK(limits_of(connection, id) == torrent::api::TorrentLimits{});
        CHECK(connection.wait<torrent::api::TorrentLimits>([&](auto reply) {
            connection.client().set_torrent_limits(id, limits, &connection.client(), reply);
        }) == limits);
        wait_until([&] { return list(connection)[0].state == State::paused; });
        resume(connection);
        wait_until([&] { return list(connection)[0].state == State::seeding; });
        TestService::stop(connection.client());
    }
    Connection connection(service.options());
    CHECK(limits_of(connection, id) == limits);
    // Long enough for the rules to be applied again.
    QEventLoop loop;
    QTimer::singleShot(3000, &loop, &QEventLoop::quit);
    loop.exec();
    CHECK(list(connection)[0].state == State::seeding);
}

TEST_CASE("adds torrents from the watched folder") {
    const Seeder seeder(Files{{"file.bin", "hello"}});
    const TempFolder watched;
    const TestService service;
    Connection connection(service.options());
    auto settings = settings_of(connection);
    settings.watched_folder = "relative";
    CHECK_THROWS(change_settings(connection, settings));
    settings.watched_folder = qt(watched.path());
    change_settings(connection, settings);

    const auto good = watched.path() / "good.torrent";
    const auto again = watched.path() / "good again.torrent";
    const auto broken = watched.path() / "broken.torrent";
    write_file(good, read_file(seeder.torrent_file()));
    write_file(again, read_file(seeder.torrent_file()));
    write_file(broken, "nonsense");
    wait_until([&] {
        return !std::filesystem::exists(good) && !std::filesystem::exists(again) &&
               !rules_status(connection).watched_folder_problem.isEmpty();
    });
    CHECK(list(connection).size() == 1);
    CHECK(rules_status(connection).watched_folder_problem.contains("broken.torrent"));
    CHECK(std::filesystem::exists(watched.path() / "good.torrent.added"));
    CHECK(std::filesystem::exists(broken));

    std::filesystem::remove(broken);
    wait_until([&] { return rules_status(connection).watched_folder_problem.isEmpty(); });

    settings.watched_folder = qt(watched.path() / "missing");
    change_settings(connection, settings);
    wait_until([&] { return !rules_status(connection).watched_folder_problem.isEmpty(); });
}
