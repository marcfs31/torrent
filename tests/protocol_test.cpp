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

TEST_CASE("the socket name does not depend on how the folder is written") {
    using torrent::socket_name;
    const QString folder = QDir::tempPath() + "/data";
    CHECK(socket_name(folder + "/") == socket_name(folder));
    CHECK(socket_name(QDir::toNativeSeparators(folder)) == socket_name(folder));
    CHECK(socket_name(folder + "2") != socket_name(folder));
}
