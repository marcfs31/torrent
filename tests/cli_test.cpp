#include "seeder.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <string>
#include <vector>

namespace {

// Runs the command line program and returns whether it succeeded.
bool run_cli(const std::vector<std::string>& arguments) {
    std::string command = "\"" TORRENT_CLI "\"";
    for (const std::string& argument : arguments) {
        command += " \"" + argument + "\"";
    }
#ifdef _WIN32
    command = "\"" + command + "\""; // cmd.exe removes the outer pair
#endif
    return std::system(command.c_str()) == 0; // NOLINT: fixed arguments from these tests
}

} // namespace

TEST_CASE("the command line downloads a magnet link and verifies it") {
    const std::string content = sample_data(300'000);
    const Seeder seeder(Files{{"file.bin", content}});
    const TempFolder folder;

    CHECK(run_cli({"get", "--no-discovery", "--verify", "-o", utf8(folder.path()), "--peer",
                   seeder.address(), seeder.magnet()}));
    CHECK((read_file(folder.path() / "sample" / "file.bin") == content));
}

TEST_CASE("the command line reports failure") {
    CHECK_FALSE(run_cli({"get", "missing.torrent"}));
    CHECK_FALSE(run_cli({}));
    CHECK(run_cli({"--version"}));
}
