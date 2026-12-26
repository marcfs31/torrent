#include <catch2/catch_session.hpp>

#include <QCoreApplication>

int main(int argc, char** argv) {
    const QCoreApplication app(argc, argv);
    qputenv("TORRENT_SERVICE", TORRENT_SERVICE_PROGRAM);
    return Catch::Session().run(argc, argv);
}
