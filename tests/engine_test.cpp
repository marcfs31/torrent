#include "engine/engine.h"
#include "seeder.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <chrono>
#include <thread>

using namespace std::chrono_literals;
using torrent::Engine;
using torrent::EngineError;
using torrent::State;
using torrent::Status;

namespace {

const torrent::EngineOptions local{.listen = local_address(), .discovery = false};

Status wait(const Engine& engine, const Engine::Id& id, State wanted = State::finished) {
    const auto deadline = std::chrono::steady_clock::now() + 60s;
    while (true) {
        Status status = engine.status(id);
        if (status.state == wanted || status.state == State::failed) {
            return status;
        }
        if (std::chrono::steady_clock::now() > deadline) {
            FAIL("Timed out in state " << static_cast<int>(status.state) << " at "
                                       << status.progress << " with " << status.peers
                                       << " peers, listening on port " << engine.listen_port());
        }
        std::this_thread::sleep_for(20ms);
    }
}

std::string torrent_with_path(const std::string& name, const std::string& path_list) {
    const std::string info = "d5:filesld6:lengthi1e4:pathl" + path_list + "eee4:name" +
                             std::to_string(name.size()) + ":" + name +
                             "12:piece lengthi16384e6:pieces20:" + std::string(20, 'x') + "e";
    return "d4:info" + info + "e";
}

} // namespace

TEST_CASE("downloads from another peer") {
    const auto flags = GENERATE(libtorrent::create_flags_t{}, libtorrent::create_torrent::v1_only,
                                libtorrent::create_torrent::v2_only);
    const bool use_magnet = GENERATE(true, false);
    const std::string large = sample_data(700'000);
    const Seeder seeder(Files{{"large.bin", large}, {"folder/ünïcode.txt", "hello"}}, flags);
    const TempFolder folder;

    {
        Engine engine(local);
        const auto id = engine.add(use_magnet ? seeder.magnet() : seeder.torrent_file(),
                                   {.folder = folder.path(), .peers = {seeder.address()}});
        const Status status = wait(engine, id);
        CHECK(status.error.empty());
        REQUIRE(status.state == State::finished);
        CHECK(status.name == "sample");
        CHECK(status.done_bytes == status.total_bytes);
        CHECK(engine.flush(id, 30s));
    }
    CHECK((read_file(folder.path() / "sample" / "large.bin") == large));
    CHECK(read_file(folder.path() / "sample" / "folder" / u8"ünïcode.txt") == "hello");
}

TEST_CASE("a recheck finds damaged files and the next run repairs them") {
    const std::string content = sample_data(300'000);
    const Seeder seeder(Files{{"file.bin", content}});
    const TempFolder folder;
    const auto file = folder.path() / "sample" / "file.bin";
    const torrent::AddOptions options{.folder = folder.path(), .peers = {seeder.address()}};
    {
        Engine engine(local);
        const auto id = engine.add(seeder.torrent_file(), options);
        REQUIRE(wait(engine, id).state == State::finished);
        REQUIRE(engine.flush(id, 30s));

        std::string damaged = content;
        damaged[100'000] = static_cast<char>(damaged[100'000] ^ 1);
        write_file(file, damaged);
        engine.recheck(id);
        REQUIRE(wait(engine, id, State::downloading).state == State::downloading);
    }
    {
        Engine engine(local);
        const auto id = engine.add(seeder.torrent_file(), options);
        REQUIRE(wait(engine, id).state == State::finished);
        REQUIRE(engine.flush(id, 30s));
    }
    CHECK((read_file(file) == content)); // extra parentheses keep binary data out of the report
}

TEST_CASE("continues from files that are already there") {
    const std::string content = sample_data(300'000);
    const Seeder seeder(Files{{"file.bin", content}});
    const TempFolder folder;
    write_file(folder.path() / "sample" / "file.bin", content);

    Engine engine(local);
    const auto id = engine.add(seeder.torrent_file(), {.folder = folder.path()});
    CHECK(wait(engine, id).state == State::finished);
}

TEST_CASE("a torrent cannot write outside its folder") {
    const std::string torrent = GENERATE(
        torrent_with_path("sample", "2:..2:..8:evil.txt"), torrent_with_path("../..", "8:evil.txt"),
        torrent_with_path("/tmp", "8:evil.txt"), torrent_with_path("sample", "11:../evil.txt"),
        torrent_with_path("sample", "11:..\\evil.txt"));
    const TempFolder folder;
    const auto file = folder.path() / "hostile.torrent";
    write_file(file, torrent);
    const auto inside = folder.path() / "a" / "b" / "downloads";

    Engine engine(local);
    const auto id = engine.add(utf8(file), {.folder = inside});
    const auto root = std::filesystem::weakly_canonical(inside);
    for (const std::string& path : engine.file_paths(id)) {
        const auto full = std::filesystem::weakly_canonical(
            std::filesystem::path(std::u8string(path.begin(), path.end())));
        INFO(path);
        CHECK(std::mismatch(root.begin(), root.end(), full.begin(), full.end()).first ==
              root.end());
    }
    CHECK(engine.file_paths(id).size() == 1);
}

TEST_CASE("explains sources it cannot use") {
    const TempFolder folder;
    const auto broken = folder.path() / "broken.torrent";
    write_file(broken, "this is not a torrent");
    const std::string source =
        GENERATE_COPY(std::string("magnet:?xt=urn:btih:nonsense"), std::string("missing.torrent"),
                      std::string("https://example.com/file.torrent"), utf8(broken), std::string());

    Engine engine(local);
    CHECK_THROWS_AS(engine.add(source, {.folder = folder.path()}), EngineError);
}

TEST_CASE("rejects bad peer addresses") {
    const std::string peer = GENERATE("127.0.0.1", "127.0.0.1:0", "127.0.0.1:70000",
                                      "127.0.0.1:12x", "example.com:80", ":80", "");
    const Seeder seeder(Files{{"file.bin", "hello"}});
    const TempFolder folder;
    Engine engine(local);
    CHECK_THROWS_AS(engine.add(seeder.torrent_file(), {.folder = folder.path(), .peers = {peer}}),
                    EngineError);
}

TEST_CASE("deleting a torrent keeps files that are not part of it") {
    const Seeder seeder(Files{{"file.bin", "hello"}});
    const TempFolder folder;
    Engine engine(local);
    const auto id =
        engine.add(seeder.torrent_file(), {.folder = folder.path(), .peers = {seeder.address()}});
    REQUIRE(wait(engine, id).state == State::finished);
    REQUIRE(engine.flush(id, 30s));
    write_file(folder.path() / "sample" / "mine.txt", "keep");

    engine.remove(id, true);
    CHECK_FALSE(engine.contains(id));
    CHECK_THROWS_AS(engine.status(id), EngineError);
    const auto deadline = std::chrono::steady_clock::now() + 30s;
    std::vector<std::pair<Engine::Id, std::string>> removed;
    while (removed.empty() && std::chrono::steady_clock::now() < deadline) {
        removed = engine.poll().removed;
        std::this_thread::sleep_for(20ms);
    }
    CHECK(removed == std::vector{std::pair{id, std::string()}});
    CHECK_FALSE(std::filesystem::exists(folder.path() / "sample" / "file.bin"));
    CHECK(read_file(folder.path() / "sample" / "mine.txt") == "keep");
}

TEST_CASE("a torrent whose folder is gone waits instead of starting over") {
    const Seeder seeder(Files{{"file.bin", "hello"}});
    const TempFolder folder;
    const auto drive = folder.path() / "drive";
    std::vector<char> data;
    Engine::Id id;
    {
        Engine engine(local);
        id = engine.add(seeder.torrent_file(), {.folder = drive, .peers = {seeder.address()}});
        data = engine.poll().to_store.at(0).second;
        REQUIRE(wait(engine, id).state == State::finished);
        REQUIRE(engine.flush(id, 30s));
    }
    std::filesystem::rename(drive, folder.path() / "unplugged");

    Engine engine(local);
    engine.load(id, data);
    CHECK(engine.status(id).state == State::failed);
    CHECK_THROWS_AS(engine.resume(id), EngineError);
    std::filesystem::rename(folder.path() / "unplugged", drive);
    engine.resume(id);
    CHECK(wait(engine, id).state == State::finished);
}

TEST_CASE("damaged stored data is refused") {
    Engine engine(local);
    CHECK_THROWS_AS(engine.load("id", {'x'}), EngineError);
}
