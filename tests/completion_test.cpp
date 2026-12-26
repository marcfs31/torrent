#include "cli/completion.h"
#include "cli/manage.h"

#include <catch2/catch_test_macros.hpp>

#include <CLI/CLI.hpp>

#include <algorithm>

namespace {

using Lines = std::vector<std::string>;

Lines complete(const std::string& word, const Lines& before) {
    CLI::App app;
    std::function<int()> action;
    torrent::cli::add_manage_commands(app, action);
    torrent::cli::add_rules_commands(app, action);
    torrent::cli::add_completion_command(app, action);
    return torrent::cli::completions(app, word, before, [] {
        torrent::api::Torrent first;
        first.id = "aaaaaaaa1111";
        first.name = "First\tone";
        torrent::api::Torrent second;
        second.id = "bbbbbbbb2222";
        second.name = "Second";
        return QList{first, second};
    });
}

bool offers(const Lines& lines, const std::string& value) {
    return std::any_of(lines.begin(), lines.end(), [&](const std::string& line) {
        return line.substr(0, line.find('\t')) == value;
    });
}

} // namespace

TEST_CASE("completes commands and options") {
    CHECK(complete("ins", {}) == Lines{"inspect\tShow what a torrent holds without adding it"});
    CHECK(offers(complete("", {"schedule"}), "remove"));
    CHECK(offers(complete("--", {"add"}), "--paused"));
    CHECK(offers(complete("-", {"add"}), "--output"));
    CHECK(offers(complete("--da", {"schedule", "add"}), "--days"));
    CHECK(complete("--p", {"list"}).empty());
    CHECK(complete("x", {"unknown"}).empty());
}

TEST_CASE("completes the values of options") {
    CHECK(complete("o", {"settings", "--discovery"}) == Lines{"on", "off"});
    CHECK(complete("--discovery=of", {"settings"}) == Lines{"--discovery=off"});
    CHECK(complete("", {"add", "-o"}) == Lines{":folders"});
    CHECK(complete("--output=/tm", {"add"}) == Lines{":folders"});
    CHECK(complete("", {"add", "--files"}).empty());
}

TEST_CASE("completes arguments") {
    CHECK(complete("", {"add"}) == Lines{":files"});
    CHECK(complete("", {"add", "--paused", "a.torrent"}) == Lines{":files"});
    CHECK(complete("", {"add", "--peer", "1.2.3.4:5", "--"}) == Lines{":files"});
    CHECK(complete("f", {"completion"}) == Lines{"fish"});
    CHECK(complete("", {"queue", "aaaaaaaa"}) == Lines{"top", "up", "down", "bottom"});
    CHECK(complete("", {"queue", "aaaaaaaa", "top"}).empty());
}

TEST_CASE("completes ids with the names of the torrents") {
    CHECK(complete("", {"show"}) == Lines{"aaaaaaaa\tFirst?one", "bbbbbbbb\tSecond"});
    CHECK(complete("b", {"show"}) == Lines{"bbbbbbbb\tSecond"});
    CHECK(complete("", {"show", "aaaaaaaa"}).empty());
    CHECK(complete("", {"pause", "aaaaaaaa"}) == Lines{"bbbbbbbb\tSecond"});
}
