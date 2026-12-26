#include "engine/watched_folder.h"

#include "engine/engine.h"
#include "seeder.h"

#include <catch2/catch_test_macros.hpp>

using torrent::WatchedFolder;
using Paths = std::vector<std::filesystem::path>;

TEST_CASE("a watched file is ready once it stops changing") {
    const TempFolder folder;
    const auto file = folder.path() / "a.torrent";
    WatchedFolder watched(folder.path());
    CHECK(watched.poll().empty());

    write_file(file, "half");
    CHECK(watched.poll().empty());
    write_file(file, "half and the rest");
    CHECK(watched.poll().empty());
    CHECK(watched.poll() == Paths{file});
    // Offered until it is answered, so nothing is lost.
    CHECK(watched.poll() == Paths{file});
}

TEST_CASE("only .torrent files directly in the watched folder count") {
    const TempFolder folder;
    write_file(folder.path() / "b.TORRENT", "x");
    write_file(folder.path() / u8"ä.torrent", "x");
    write_file(folder.path() / "notes.txt", "x");
    write_file(folder.path() / "a.torrent.part", "x");
    write_file(folder.path() / "empty.torrent", "");
    write_file(folder.path() / "inside" / "c.torrent", "x");
    std::filesystem::create_directories(folder.path() / "folder.torrent");

    WatchedFolder watched(folder.path());
    CHECK(watched.poll().empty());
    CHECK(watched.poll() == Paths{folder.path() / "b.TORRENT", folder.path() / u8"ä.torrent"});
}

TEST_CASE("an added file is renamed and not offered again") {
    const TempFolder folder;
    const auto file = folder.path() / "a.torrent";
    write_file(folder.path() / "a.torrent.added", "older");
    write_file(file, "new");
    {
        WatchedFolder watched(folder.path());
        CHECK(watched.poll().empty());
        REQUIRE(watched.poll() == Paths{file});
        CHECK(watched.added(file));
        CHECK(watched.poll().empty());
        CHECK(watched.poll().empty());
    }
    CHECK(read_file(folder.path() / "a.torrent.added") == "older");
    CHECK(read_file(folder.path() / "a.torrent.2.added") == "new");

    WatchedFolder after_restart(folder.path());
    CHECK(after_restart.poll().empty());
    CHECK(after_restart.poll().empty());
}

TEST_CASE("a file that failed is offered again after it changes") {
    const TempFolder folder;
    const auto file = folder.path() / "a.torrent";
    write_file(file, "broken");
    WatchedFolder watched(folder.path());
    CHECK(watched.poll().empty());
    REQUIRE(watched.poll() == Paths{file});
    watched.failed(file);
    CHECK(watched.poll().empty());
    CHECK(watched.poll().empty());

    write_file(file, "repaired now");
    CHECK(watched.poll().empty());
    CHECK(watched.poll() == Paths{file});
}

TEST_CASE("says when the watched folder cannot be read") {
    const TempFolder folder;
    WatchedFolder watched(folder.path() / "missing");
    CHECK_THROWS_AS(watched.poll(), torrent::EngineError);
}
