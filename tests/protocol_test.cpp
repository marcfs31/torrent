#include "cli/manage.h"
#include "protocol/json.h"
#include "protocol/location.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <QDir>
#include <QJsonDocument>

#include <stdexcept>

using namespace torrent::api;

namespace {

template <class T> T there_and_back(const T& value) {
    return parse<T>(QJsonDocument::fromJson(QJsonDocument(to_json(value)).toJson()).object());
}

} // namespace

TEST_CASE("values survive the trip through JSON") {
    Torrent torrent;
    torrent.id = "abc";
    torrent.name = QString::fromUtf8("ünï\n\"code\"");
    torrent.state = State::paused;
    torrent.finished = true;
    torrent.progress = 0.25;
    torrent.total_bytes = qint64{5} << 40;
    torrent.uploaded_bytes = (qint64{1} << 53) - 1;
    torrent.peers = 3;
    CHECK(there_and_back(torrent) == torrent);

    AddRequest request;
    request.source = "magnet:?";
    request.peers = {"127.0.0.1:1"};
    CHECK(there_and_back(request) == request);
    request.wanted_files = {2, 5};
    CHECK(there_and_back(request) == request);

    Preview preview;
    preview.files = {{0, "a/b", 5, 0, true}, {3, "c", 6, 1, false}};
    CHECK(there_and_back(preview) == preview);

    Settings settings;
    settings.schedule = {{{0, 6}, 60, 1440, true, 0, 0}, {{2}, 0, 5, false, 7, 8}};
    settings.seeding.ratio = 1.1;
    settings.watched_folder = "/watched";
    CHECK(there_and_back(settings) == settings);

    TorrentLimits limits;
    CHECK(there_and_back(limits) == limits);
    limits.seeding = SeedingLimits{};
    CHECK(there_and_back(limits) == limits);
    limits.seeding = SeedingLimits{0.0, 90};
    CHECK(there_and_back(limits) == limits);

    const RulesStatus status{true, 1, 2, "Problem."};
    CHECK(there_and_back(status) == status);
}

TEST_CASE("null clears a seeding limit and a missing one keeps it") {
    SeedingLimits limits{2.0, 60};
    from_json({{"minutes", QJsonValue()}}, limits);
    CHECK(limits == SeedingLimits{2.0, {}});

    TorrentLimits torrent;
    torrent.seeding = limits;
    from_json({{"upload_limit", 5}}, torrent);
    CHECK(torrent.seeding == limits);
    from_json({{"seeding", QJsonValue()}}, torrent);
    CHECK_FALSE(torrent.seeding);
    CHECK_THROWS_AS(from_json({{"seeding", 5}}, torrent), JsonError);
}

TEST_CASE("missing and unknown fields are fine, wrong types are not") {
    Settings settings;
    settings.upload_limit = 7;
    from_json({{"download_limit", 5}, {"from_the_future", true}}, settings);
    CHECK(settings.download_limit == 5);
    CHECK(settings.upload_limit == 7);

    const QJsonObject bad = GENERATE(
        QJsonObject{{"download_limit", "5"}}, QJsonObject{{"download_limit", 1.5}},
        QJsonObject{{"download_limit", 1e30}}, QJsonObject{{"download_limit", QJsonValue()}},
        QJsonObject{{"discovery", 1}}, QJsonObject{{"download_folder", QJsonArray{}}});
    CHECK_THROWS_AS(from_json(bad, settings), JsonError);
    CHECK_THROWS_AS(parse<Torrent>({{"state", "asleep"}}), JsonError);
    CHECK_THROWS_AS(parse<Preview>({{"files", QJsonArray{1}}}), JsonError);
}

TEST_CASE("reads file numbers") {
    using torrent::cli::parse_indexes;
    CHECK(parse_indexes("3") == std::vector{3});
    CHECK(parse_indexes("0,2-4,7") == std::vector{0, 2, 3, 4, 7});
    const std::string bad = GENERATE("", ",", "1,", "a", "-1", "3-1", "1-", "1 2", "99999999999");
    INFO(bad);
    CHECK_THROWS_AS(parse_indexes(bad), std::invalid_argument);
}

TEST_CASE("reads speeds") {
    using torrent::cli::parse_speed;
    CHECK(parse_speed("none") == 0);
    CHECK(parse_speed("0") == 0);
    CHECK(parse_speed("1500") == 1500);
    CHECK(parse_speed("500K") == 512'000);
    CHECK(parse_speed("1.5M") == 1'572'864);
    const std::string bad = GENERATE("", "-1", "fast", "5G", "9999999M", "nan", "1K2");
    INFO(bad);
    CHECK_THROWS_AS(parse_speed(bad), std::invalid_argument);
}

TEST_CASE("reads days") {
    using torrent::cli::parse_days;
    CHECK(parse_days("mon") == std::vector{0});
    CHECK(parse_days("Mon-Fri,sun") == std::vector{0, 1, 2, 3, 4, 6});
    CHECK(parse_days("sat-mon") == std::vector{0, 5, 6});
    CHECK(parse_days("daily") == std::vector{0, 1, 2, 3, 4, 5, 6});
    const std::string bad = GENERATE("", "monday", "mon-", "mon,,tue", "0");
    INFO(bad);
    CHECK_THROWS_AS(parse_days(bad), std::invalid_argument);
}

TEST_CASE("reads times of day") {
    using torrent::cli::parse_time;
    CHECK(parse_time("00:00") == 0);
    CHECK(parse_time("9:05") == 545);
    CHECK(parse_time("24:00") == 1440);
    const std::string bad = GENERATE("", "9", "24:01", "25:00", "12:60", "12:5", "-1:00", "12:-5");
    INFO(bad);
    CHECK_THROWS_AS(parse_time(bad), std::invalid_argument);
}

TEST_CASE("reads seeding limits") {
    using torrent::cli::parse_minutes;
    using torrent::cli::parse_ratio;
    CHECK(parse_minutes("90m") == 90);
    CHECK(parse_minutes("12h") == 720);
    CHECK(parse_minutes("2d") == 2880);
    CHECK_FALSE(parse_minutes("none"));
    CHECK(parse_ratio("1.5") == 1.5);
    CHECK(parse_ratio("0") == 0.0);
    CHECK_FALSE(parse_ratio("none"));
    const std::string bad = GENERATE("", "-1", "m", "x", "-1d", "1.5.5", "99999999d");
    INFO(bad);
    CHECK_THROWS_AS(parse_minutes(bad), std::invalid_argument);
    CHECK_THROWS_AS(parse_ratio(bad), std::invalid_argument);
}

TEST_CASE("the socket name does not depend on how the folder is written") {
    using torrent::socket_name;
    const QString folder = QDir::tempPath() + "/data";
    CHECK(socket_name(folder + "/") == socket_name(folder));
    CHECK(socket_name(QDir::toNativeSeparators(folder)) == socket_name(folder));
    CHECK(socket_name(folder + "2") != socket_name(folder));
}
