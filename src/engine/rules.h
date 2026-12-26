#pragma once

#include "engine/engine.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace torrent {

// Limits that replace the normal ones during part of the week, in local time.
struct ScheduleEntry {
    std::array<bool, 7> days{}; // Monday first
    // Minutes since midnight. An entry that ends before it starts runs into the next day,
    // and belongs to the day it starts on. Use 0 and 1440 for a whole day.
    int start = 0;
    int end = 0;
    bool pause = false; // stops all transfers, and the limits are ignored
    SpeedLimits speed{};

    bool operator==(const ScheduleEntry&) const = default;
};

// Seeding stops when either limit is reached. Without a limit it goes on.
struct SeedingLimits {
    std::optional<double> ratio{}; // uploaded bytes divided by the size of the download
    std::optional<std::chrono::minutes> time{};

    bool operator==(const SeedingLimits&) const = default;
};

struct Rules {
    QueueLimits queue{.downloads = 3, .seeds = 5};
    SpeedLimits speed{};
    std::vector<ScheduleEntry> schedule{}; // the first entry that matches applies
    SeedingLimits seeding{};

    bool operator==(const Rules&) const = default;
};

// What to save for each torrent.
struct TorrentRules {
    std::optional<SeedingLimits> seeding{}; // replaces the limits for all torrents
    // The limits that already stopped this torrent. They do not stop it again, so a person can
    // resume it and keep seeding. Different limits do.
    std::optional<SeedingLimits> stopped_by{};

    bool operator==(const TorrentRules&) const = default;
};

struct LocalTime {
    int weekday = 0; // 0 is Monday
    int minute = 0;  // since midnight
};

LocalTime local_time(std::chrono::system_clock::time_point time);

// Why the rules cannot be used, or empty when they can.
std::string problem_with(const Rules& rules);
std::string problem_with(const SeedingLimits& limits);

// The entry that applies at that time, or null for the normal limits.
const ScheduleEntry* find_entry(const std::vector<ScheduleEntry>& schedule, LocalTime time);

bool reached(const SeedingLimits& limits, const Status& status);

// Applies the rules to an engine. Call tick() every few seconds.
class RuleRunner {
public:
    // The engine has to outlive this.
    explicit RuleRunner(Engine& engine) : engine_(engine) {}

    // Takes effect at the next tick(). Throws EngineError and keeps the old rules if these
    // cannot be used.
    void set_rules(Rules rules);
    [[nodiscard]] const Rules& rules() const { return rules_; }

    // Torrents that were not passed here have no rules of their own. Throws EngineError.
    void set_torrent(const Engine::Id& id, const TorrentRules& rules);
    [[nodiscard]] TorrentRules torrent(const Engine::Id& id) const;
    // Call this when a torrent is removed from the engine.
    void forget(const Engine::Id& id) { torrents_.erase(id); }

    // Returns the torrents that reached their seeding limit and were paused. Save their
    // torrent() rules, because stopped_by changed.
    std::vector<Engine::Id> tick(LocalTime now);

    // What the last tick() applied, after the schedule.
    [[nodiscard]] SpeedLimits speed() const { return speed_.value_or(SpeedLimits{}); }
    [[nodiscard]] bool paused_by_schedule() const { return paused_.value_or(false); }

private:
    [[nodiscard]] bool has_seeding_limits() const;

    Engine& engine_;
    Rules rules_;
    std::map<Engine::Id, TorrentRules> torrents_;
    // Empty until the first tick applies them.
    std::optional<QueueLimits> queue_;
    std::optional<SpeedLimits> speed_;
    std::optional<bool> paused_;
};

} // namespace torrent
