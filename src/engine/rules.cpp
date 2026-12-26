#include "engine/rules.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <utility>

namespace torrent {

namespace {

constexpr int minutes_per_day = 24 * 60;

bool valid(const SpeedLimits& limits) {
    return limits.download >= 0 && limits.upload >= 0;
}

bool matches(const ScheduleEntry& entry, LocalTime time) {
    const auto day = static_cast<std::size_t>(time.weekday);
    if (entry.start < entry.end) {
        return entry.days.at(day) && time.minute >= entry.start && time.minute < entry.end;
    }
    const std::size_t day_before = (day + 6) % 7;
    return (entry.days.at(day) && time.minute >= entry.start) ||
           (entry.days.at(day_before) && time.minute < entry.end);
}

} // namespace

LocalTime local_time(std::chrono::system_clock::time_point time) {
    const std::time_t seconds = std::chrono::system_clock::to_time_t(time);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &seconds);
#else
    localtime_r(&seconds, &local);
#endif
    return {(local.tm_wday + 6) % 7, (local.tm_hour * 60) + local.tm_min};
}

std::string problem_with(const SeedingLimits& limits) {
    if (limits.ratio && !(std::isfinite(*limits.ratio) && *limits.ratio >= 0)) {
        return "The seeding ratio has to be 0 or more.";
    }
    if (limits.time && *limits.time < std::chrono::minutes(0)) {
        return "The seeding time has to be 0 or more.";
    }
    return {};
}

std::string problem_with(const Rules& rules) {
    if (rules.queue.downloads < 0 || rules.queue.seeds < 0) {
        return "The number of active torrents has to be 0 or more.";
    }
    if (!valid(rules.speed)) {
        return "Speed limits have to be 0 or more.";
    }
    for (const ScheduleEntry& entry : rules.schedule) {
        if (std::none_of(entry.days.begin(), entry.days.end(), [](bool day) { return day; })) {
            return "Every schedule entry needs at least one day.";
        }
        if (entry.start < 0 || entry.start >= minutes_per_day || entry.end < 0 ||
            entry.end > minutes_per_day) {
            return "Schedule times have to be within one day.";
        }
        if (entry.start == entry.end) {
            return "A schedule entry cannot start and end at the same time.";
        }
        if (!valid(entry.speed)) {
            return "Speed limits have to be 0 or more.";
        }
    }
    return problem_with(rules.seeding);
}

const ScheduleEntry* find_entry(const std::vector<ScheduleEntry>& schedule, LocalTime time) {
    const auto found = std::find_if(schedule.begin(), schedule.end(),
                                    [&](const auto& entry) { return matches(entry, time); });
    return found == schedule.end() ? nullptr : &*found;
}

bool reached(const SeedingLimits& limits, const Status& status) {
    // A seed that waits for its turn can have reached the limit as well.
    if (!status.finished || (status.state != State::finished && status.state != State::queued)) {
        return false;
    }
    if (limits.time && std::chrono::seconds(status.seeding_seconds) >= *limits.time) {
        return true;
    }
    return limits.ratio && status.done_bytes > 0 &&
           static_cast<double>(status.uploaded_bytes) >=
               *limits.ratio * static_cast<double>(status.done_bytes);
}

void RuleRunner::set_rules(Rules rules) {
    if (const std::string problem = problem_with(rules); !problem.empty()) {
        throw EngineError(problem);
    }
    rules_ = std::move(rules);
}

void RuleRunner::set_torrent(const Engine::Id& id, const TorrentRules& rules) {
    if (rules.seeding) {
        if (const std::string problem = problem_with(*rules.seeding); !problem.empty()) {
            throw EngineError(problem);
        }
    }
    torrents_[id] = rules;
}

TorrentRules RuleRunner::torrent(const Engine::Id& id) const {
    const auto found = torrents_.find(id);
    return found == torrents_.end() ? TorrentRules{} : found->second;
}

bool RuleRunner::has_seeding_limits() const {
    return rules_.seeding != SeedingLimits{} ||
           std::any_of(torrents_.begin(), torrents_.end(), [](const auto& torrent) {
               return torrent.second.seeding && *torrent.second.seeding != SeedingLimits{};
           });
}

std::vector<Engine::Id> RuleRunner::tick(LocalTime now) {
    const ScheduleEntry* const entry = find_entry(rules_.schedule, now);
    const bool pause = entry != nullptr && entry->pause;
    const SpeedLimits speed = entry != nullptr && !pause ? entry->speed : rules_.speed;

    if (queue_ != rules_.queue) {
        engine_.set_queue_limits(rules_.queue);
        queue_ = rules_.queue;
    }
    if (speed_ != speed) {
        engine_.set_speed_limits(speed);
        speed_ = speed;
    }
    if (paused_ != pause) {
        engine_.set_all_paused(pause);
        paused_ = pause;
    }

    std::vector<Engine::Id> stopped;
    if (!has_seeding_limits()) {
        return stopped; // saves asking for the status of every torrent
    }
    for (const auto& [id, status] : engine_.statuses()) {
        TorrentRules torrent = this->torrent(id);
        const SeedingLimits limits = torrent.seeding.value_or(rules_.seeding);
        if (torrent.stopped_by != limits && reached(limits, status)) {
            engine_.pause(id);
            torrent.stopped_by = limits;
            torrents_[id] = torrent;
            stopped.push_back(id);
        }
    }
    return stopped;
}

} // namespace torrent
