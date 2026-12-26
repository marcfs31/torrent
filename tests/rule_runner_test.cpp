#include "engine/rules.h"
#include "seeder.h"

#include <catch2/catch_test_macros.hpp>

#include <functional>
#include <thread>

using namespace std::chrono_literals;
using torrent::Engine;
using torrent::EngineError;
using torrent::LocalTime;
using torrent::RuleRunner;
using torrent::Rules;
using torrent::SeedingLimits;
using torrent::SpeedLimits;
using torrent::State;
using Ids = std::vector<Engine::Id>;

namespace {

const torrent::EngineOptions local{.listen = local_address(), .discovery = false};
constexpr LocalTime monday_noon{0, 12 * 60};
constexpr LocalTime tuesday_noon{1, 12 * 60};

void wait_for(const std::function<bool()>& done) {
    const auto deadline = std::chrono::steady_clock::now() + 60s;
    while (!done()) {
        if (std::chrono::steady_clock::now() > deadline) {
            FAIL("Timed out");
        }
        std::this_thread::sleep_for(20ms);
    }
}

// True if nothing arrives for a while.
bool stands_still(const Engine& engine, const Engine::Id& id) {
    const auto before = engine.status(id).done_bytes;
    std::this_thread::sleep_for(1500ms);
    return engine.status(id).done_bytes == before;
}

} // namespace

TEST_CASE("the queue starts the next download when one finishes") {
    const Seeder first(Files{{"a.bin", sample_data(200'000)}});
    const Seeder second(Files{{"b.bin", sample_data(200'001)}});
    const TempFolder folder;
    Engine engine(local);
    RuleRunner runner(engine);
    runner.set_rules({.queue = {.downloads = 1, .seeds = 0}});
    CHECK(runner.tick(monday_noon).empty());

    // The first one has no peers, so it cannot finish yet.
    const auto a = engine.add(first.torrent_file(), {folder.path(), {}});
    wait_for([&] { return engine.status(a).state == State::downloading; });
    const auto b = engine.add(second.torrent_file(), {folder.path(), {second.address()}});
    CHECK(engine.status(a).queue_position == 0);
    CHECK(engine.status(b).queue_position == 1);
    wait_for([&] { return engine.status(b).state == State::queued; });

    engine.move_in_queue(b, 0);
    CHECK(engine.status(a).queue_position == 1);
    wait_for([&] { return engine.status(b).state == State::finished; });
    wait_for([&] { return engine.status(a).state == State::downloading; });
}

TEST_CASE("the schedule pauses and resumes transfers") {
    const Seeder seeder(Files{{"a.bin", sample_data(200'000)}});
    const TempFolder folder;
    Engine engine(local);
    RuleRunner runner(engine);
    Rules rules;
    rules.schedule = {{.days = {true}, .start = 0, .end = 1440, .pause = true}};
    runner.set_rules(rules);
    CHECK(runner.tick(monday_noon).empty());
    CHECK(runner.paused_by_schedule());

    const auto id = engine.add(seeder.torrent_file(), {folder.path(), {seeder.address()}});
    CHECK(stands_still(engine, id));
    CHECK(engine.status(id).state != State::finished);
    CHECK(engine.status(id).state != State::paused);

    CHECK(runner.tick(tuesday_noon).empty());
    CHECK_FALSE(runner.paused_by_schedule());
    wait_for([&] { return engine.status(id).state == State::finished; });
}

TEST_CASE("the schedule changes the speed limits") {
    Engine engine(local);
    RuleRunner runner(engine);
    Rules rules;
    rules.speed = {.download = 2000, .upload = 1000};
    rules.schedule = {{.days = {true}, .start = 0, .end = 1440, .speed = {.upload = 500}}};
    runner.set_rules(rules);
    runner.tick(monday_noon);
    CHECK(runner.speed() == SpeedLimits{0, 500});
    runner.tick(tuesday_noon);
    CHECK(runner.speed() == rules.speed);
}

TEST_CASE("a torrent can have its own speed limit") {
    const Seeder seeder(Files{{"a.bin", sample_data(400'000)}});
    const TempFolder folder;
    Engine engine(local);
    const auto id = engine.add(seeder.torrent_file(), {folder.path(), {seeder.address()}});
    CHECK(engine.speed_limits(id) == SpeedLimits{});
    engine.set_speed_limits(id, {.download = 100'000, .upload = 7000});
    CHECK(engine.speed_limits(id) == SpeedLimits{100'000, 7000});

    // Without the limit this takes a fraction of a second.
    wait_for([&] { return engine.status(id).done_bytes > 0; });
    std::this_thread::sleep_for(1s);
    CHECK(engine.status(id).state == State::downloading);
    engine.set_speed_limits(id, {});
    wait_for([&] { return engine.status(id).state == State::finished; });
}

TEST_CASE("a torrent stops at its seeding limit, once") {
    const std::string content = sample_data(200'000);
    const Seeder seeder(Files{{"a.bin", content}});
    const TempFolder folder;
    write_file(folder.path() / "sample" / "a.bin", content);
    Engine engine(local);
    RuleRunner runner(engine);
    runner.set_rules({});
    const auto id = engine.add(seeder.torrent_file(), {folder.path(), {}});
    wait_for([&] { return engine.status(id).state == State::finished; });
    CHECK(runner.tick(monday_noon).empty());

    const SeedingLimits now{.time = 0min};
    runner.set_rules({.seeding = now});
    CHECK(runner.tick(monday_noon) == Ids{id});
    CHECK(engine.status(id).state == State::paused);
    CHECK(runner.torrent(id).stopped_by == now);

    // A person can keep seeding after the limit, also after a restart.
    engine.resume(id);
    wait_for([&] { return engine.status(id).state == State::finished; });
    CHECK(runner.tick(monday_noon).empty());
    RuleRunner after_restart(engine);
    after_restart.set_rules(runner.rules());
    after_restart.set_torrent(id, runner.torrent(id));
    CHECK(after_restart.tick(monday_noon).empty());

    // The torrent's own limits replace the general ones, and are new, so they apply.
    runner.set_torrent(id, {.seeding = SeedingLimits{.ratio = 1.0}, .stopped_by = now});
    CHECK(runner.tick(monday_noon).empty());
    runner.set_torrent(id, {.seeding = SeedingLimits{.ratio = 0.0}, .stopped_by = now});
    CHECK(runner.tick(monday_noon) == Ids{id});

    runner.forget(id);
    CHECK(runner.torrent(id) == torrent::TorrentRules{});
}

TEST_CASE("rules that cannot be used change nothing") {
    Engine engine(local);
    RuleRunner runner(engine);
    const Rules before = runner.rules();
    CHECK_THROWS_AS(runner.set_rules({.queue = {.downloads = -1}}), EngineError);
    CHECK(runner.rules() == before);
}
