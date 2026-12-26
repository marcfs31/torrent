#include "engine/rules.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <ctime>
#include <limits>

using namespace std::chrono_literals;
using torrent::find_entry;
using torrent::Rules;
using torrent::ScheduleEntry;
using torrent::SeedingLimits;
using torrent::State;
using torrent::Status;

namespace {

constexpr int monday = 0;
constexpr int tuesday = 1;
constexpr int sunday = 6;

constexpr int at(int hour, int minute = 0) {
    return (hour * 60) + minute;
}

ScheduleEntry entry_on(int day, int start, int end) {
    ScheduleEntry entry;
    entry.days.at(static_cast<std::size_t>(day)) = true;
    entry.start = start;
    entry.end = end;
    return entry;
}

Status seeding(std::int64_t size, std::int64_t uploaded, std::chrono::seconds time) {
    Status status;
    status.state = State::finished;
    status.finished = true;
    status.done_bytes = size;
    status.uploaded_bytes = uploaded;
    status.seeding_seconds = time.count();
    return status;
}

} // namespace

TEST_CASE("a schedule entry applies from its start up to its end") {
    const std::vector schedule{entry_on(monday, at(9), at(17))};
    CHECK(find_entry(schedule, {monday, at(8, 59)}) == nullptr);
    CHECK(find_entry(schedule, {monday, at(9)}) == schedule.data());
    CHECK(find_entry(schedule, {monday, at(16, 59)}) == schedule.data());
    CHECK(find_entry(schedule, {monday, at(17)}) == nullptr);
    CHECK(find_entry(schedule, {tuesday, at(12)}) == nullptr);
}

TEST_CASE("a schedule entry can run past midnight") {
    const std::vector schedule{entry_on(sunday, at(23), at(6))};
    CHECK(find_entry(schedule, {sunday, at(5)}) == nullptr);
    CHECK(find_entry(schedule, {sunday, at(23)}) == schedule.data());
    CHECK(find_entry(schedule, {monday, at(5, 59)}) == schedule.data());
    CHECK(find_entry(schedule, {monday, at(6)}) == nullptr);
    CHECK(find_entry(schedule, {monday, at(23)}) == nullptr);
}

TEST_CASE("a schedule entry can cover a whole day") {
    const std::vector schedule{entry_on(monday, 0, at(24))};
    CHECK(find_entry(schedule, {sunday, at(23, 59)}) == nullptr);
    CHECK(find_entry(schedule, {monday, 0}) == schedule.data());
    CHECK(find_entry(schedule, {monday, at(23, 59)}) == schedule.data());
    CHECK(find_entry(schedule, {tuesday, 0}) == nullptr);
}

TEST_CASE("the first schedule entry that matches applies") {
    const std::vector schedule{entry_on(monday, at(10), at(11)), entry_on(monday, 0, at(24))};
    CHECK(find_entry(schedule, {monday, at(10)}) == schedule.data());
    CHECK(find_entry(schedule, {monday, at(11)}) == &schedule[1]);
}

TEST_CASE("local time counts days from Monday") {
    std::tm date{};
    date.tm_year = 2026 - 1900;
    date.tm_mon = 11;
    date.tm_mday = GENERATE(21, 27); // Monday and Sunday
    date.tm_hour = 13;
    date.tm_min = 45;
    date.tm_isdst = -1;
    const auto time =
        torrent::local_time(std::chrono::system_clock::from_time_t(std::mktime(&date)));
    CHECK(time.weekday == date.tm_mday - 21);
    CHECK(time.minute == at(13, 45));
}

TEST_CASE("seeding stops at the first limit it reaches") {
    const SeedingLimits both{1.5, 60min};
    CHECK_FALSE(reached(both, seeding(1000, 1499, 59min)));
    CHECK(reached(both, seeding(1000, 1500, 0min)));
    CHECK(reached(both, seeding(1000, 0, 60min)));
    CHECK(reached({0.0, {}}, seeding(1000, 0, 0min)));
    CHECK_FALSE(reached({}, seeding(1000, 1'000'000, 10000min)));
}

TEST_CASE("seeding limits do not apply before the download is finished") {
    Status status = seeding(1000, 5000, 100min);
    status.state = GENERATE(State::downloading, State::queued);
    status.finished = false;
    CHECK_FALSE(reached({1.0, 1min}, status));
}

TEST_CASE("seeding limits apply to seeds that run or wait for their turn") {
    Status status = seeding(1000, 5000, 100min);
    status.state = State::queued;
    CHECK(reached({1.0, 1min}, status));
    status.state = GENERATE(State::paused, State::checking, State::failed);
    CHECK_FALSE(reached({1.0, 1min}, status));
}

TEST_CASE("explains rules that cannot be used") {
    Rules rules;
    REQUIRE(problem_with(rules).empty());
    SECTION("negative queue") {
        rules.queue.downloads = -1;
    }
    SECTION("negative speed") {
        rules.speed.upload = -1;
    }
    SECTION("no days") {
        rules.schedule = {{.start = 1, .end = 2}};
    }
    SECTION("same start and end") {
        rules.schedule = {entry_on(monday, 60, 60)};
    }
    SECTION("start after the day") {
        rules.schedule = {entry_on(monday, at(24), 60)};
    }
    SECTION("end after the day") {
        rules.schedule = {entry_on(monday, 0, at(24) + 1)};
    }
    SECTION("negative ratio") {
        rules.seeding.ratio = -0.1;
    }
    SECTION("ratio that is not a number") {
        rules.seeding.ratio = std::numeric_limits<double>::quiet_NaN();
    }
    SECTION("negative time") {
        rules.seeding.time = -1min;
    }
    CHECK_FALSE(problem_with(rules).empty());
}
