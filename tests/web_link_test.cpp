#include "seeder.h"
#include "web/web_link.h"
#include "website.h"

#include <catch2/catch_test_macros.hpp>

#include <QEventLoop>
#include <QTimer>

using torrent::WebDownload;
using torrent::WebTorrent;

namespace {

struct Outcome {
    WebTorrent torrent;
    QString problem;
};

Outcome download(const QString& link) {
    QNetworkAccessManager network;
    WebDownload download(network, link);
    Outcome outcome{{}, "Timed out"};
    QEventLoop loop;
    QTimer::singleShot(20'000, &loop, &QEventLoop::quit);
    QObject::connect(&download, &WebDownload::finished, &loop, [&](const WebTorrent& torrent) {
        outcome = {torrent, {}};
        loop.quit();
    });
    QObject::connect(&download, &WebDownload::failed, &loop, [&](const QString& reason) {
        outcome.problem = reason;
        loop.quit();
    });
    loop.exec();
    return outcome;
}

} // namespace

TEST_CASE("tells web links from other sources") {
    CHECK(torrent::is_web_link("https://example.com/a.torrent"));
    CHECK(torrent::is_web_link("HTTP://example.com"));
    CHECK_FALSE(torrent::is_web_link("magnet:?xt=1"));
    CHECK_FALSE(torrent::is_web_link("/home/http://a.torrent"));
}

TEST_CASE("downloads the file behind a web link") {
    const Website site({{"/a.torrent", {"d4:infoe"}},
                        {"/moved", {"", "302 Found", "a.torrent"}},
                        {"/magnet", {"", "301 Moved", "magnet:?xt=urn:btih:abc&dn=a%20b"}}});
    CHECK(download(site.link("/a.torrent")).torrent.file == "d4:infoe");
    CHECK(download(site.link("/moved")).torrent.file == "d4:infoe");
    const Outcome magnet = download(site.link("/magnet"));
    CHECK(magnet.torrent.magnet == "magnet:?xt=urn:btih:abc&dn=a%20b");
    CHECK(magnet.torrent.file.isEmpty());
}

TEST_CASE("explains why a web link does not work") {
    const Website site({{"/page", {"<html>Sign in</html>"}},
                        {"/empty", {""}},
                        {"/private", {"no", "403 Forbidden"}},
                        {"/large", {QByteArray(11'000'000, 'd')}},
                        {"/loop", {"", "302 Found", "/loop"}},
                        {"/local", {"", "302 Found", "file:///etc/passwd"}}});
    CHECK(download(site.link("/page")).problem.contains("does not lead to a .torrent file"));
    CHECK(download(site.link("/empty")).problem.contains("does not lead to a .torrent file"));
    CHECK(download(site.link("/missing")).problem.contains("error 404"));
    CHECK(download(site.link("/private")).problem.contains("sign in"));
    CHECK(download(site.link("/large")).problem.contains("too large"));
    CHECK(download(site.link("/loop")).problem.contains("too many times"));
    CHECK(download(site.link("/local")).problem.contains("not secure"));
    CHECK(download("http://").problem.contains("not valid"));
    CHECK(download("http://127.0.0.1:1/a.torrent").problem.contains("Could not download"));
}
