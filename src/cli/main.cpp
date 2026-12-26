#include "engine/engine.h"
#include "engine/text.h"

#include <CLI/CLI.hpp>

#include <chrono>
#include <csignal>
#include <exception>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace {

using torrent::Engine;
using torrent::State;
using torrent::Status;
using Clock = std::chrono::steady_clock;

constexpr int exit_failed = 1;
constexpr int exit_interrupted = 130;

volatile std::sig_atomic_t interrupted = 0;

extern "C" void on_interrupt(int /*signal*/) {
    interrupted = 1;
}

struct GetOptions {
    std::string source;
    std::string folder = ".";
    std::vector<std::string> peers;
    bool verify = false;
    bool no_discovery = false;
};

// Whether progress can be redrawn in place.
bool is_terminal() {
#ifdef _WIN32
    HANDLE console = GetStdHandle(STD_ERROR_HANDLE);
    DWORD mode = 0;
    return GetConsoleMode(console, &mode) != 0 &&
           SetConsoleMode(console, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
#else
    return isatty(STDERR_FILENO) != 0;
#endif
}

std::string describe(const Status& status) {
    const std::string percent = std::to_string(static_cast<int>(status.progress * 100)) + "%";
    const std::string peers =
        std::to_string(status.peers) + (status.peers == 1 ? " peer" : " peers");
    switch (status.state) {
    case State::fetching_metadata:
        return "Fetching torrent details, " + peers;
    case State::checking:
        return "Checking files, " + percent;
    default:
        return percent + " of " + torrent::format_bytes(status.total_bytes) + ", " +
               torrent::format_bytes(status.download_rate) + "/s down, " +
               torrent::format_bytes(status.upload_rate) + "/s up, " + peers;
    }
}

// Shows one line that updates in place, or an occasional new line when output goes to a file.
class Progress {
public:
    void show(const Status& status) {
        const auto now = Clock::now();
        if (shown_ && now - last_ < (terminal_ ? std::chrono::milliseconds(500)
                                               : std::chrono::milliseconds(10'000))) {
            return;
        }
        last_ = now;
        shown_ = true;
        if (terminal_) {
            std::cerr << "\r\x1b[K" << describe(status) << std::flush;
        } else {
            std::cerr << describe(status) << '\n';
        }
    }

    void clear() {
        if (terminal_ && shown_) {
            std::cerr << "\r\x1b[K" << std::flush;
        }
        shown_ = false;
    }

private:
    bool terminal_ = is_terminal();
    bool shown_ = false;
    Clock::time_point last_;
};

// Follows a torrent until it is finished, fails or the user stops it.
Status follow(const Engine& engine, Engine::Id id, Progress& progress) {
    while (true) {
        Status status = engine.status(id);
        if (interrupted != 0 || status.state == State::finished || status.state == State::failed) {
            progress.clear();
            return status;
        }
        progress.show(status);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

int stopped(const Status& status) {
    if (status.state == State::failed) {
        std::cerr << "The download failed: " << torrent::printable(status.error) << '\n';
        return exit_failed;
    }
    std::cerr << "Stopped. Run the same command again to continue.\n";
    return exit_interrupted;
}

int get(const GetOptions& options) {
    torrent::EngineOptions engine_options;
    engine_options.discovery = !options.no_discovery;
    Engine engine(engine_options);

    const std::u8string folder(options.folder.begin(), options.folder.end());
    const Engine::Id id = engine.add(options.source, {folder, options.peers});

    Progress progress;
    Status status = follow(engine, id, progress);
    if (status.state != State::finished) {
        return stopped(status);
    }
    if (!engine.flush(id, std::chrono::minutes(5))) {
        std::cerr << "The disk took too long to save the files.\n";
        return exit_failed;
    }
    if (options.verify) {
        engine.recheck(id);
        status = follow(engine, id, progress);
    } else {
        status = engine.status(id);
    }
    if (status.state != State::finished) {
        return stopped(status);
    }
    std::cout << "Downloaded " << torrent::printable(status.name) << " ("
              << torrent::format_bytes(status.total_bytes) << ")\n";
    return 0;
}

int run(int argc, char** argv) {
    CLI::App app("Downloads torrents.", "torrent");
    argv = app.ensure_utf8(argv);
    app.set_version_flag("--version", "torrent " TORRENT_APP_VERSION " (libtorrent " +
                                          Engine::library_version() + ")");
    app.require_subcommand(1);

    GetOptions options;
    CLI::App* const get_command =
        app.add_subcommand("get", "Download a torrent, then exit. Every piece is checked.");
    get_command->add_option("source", options.source, "Magnet link or .torrent file")->required();
    get_command->add_option("-o,--output", options.folder, "Folder to save to")
        ->capture_default_str();
    get_command->add_flag("--verify", options.verify,
                          "Read the finished files back from disk and check them again");
    get_command->add_option("--peer", options.peers, "Also connect to this peer (address:port)")
        ->allow_extra_args(false);
    get_command->add_flag("--no-discovery", options.no_discovery,
                          "Use only trackers and --peer to find peers");
    CLI11_PARSE(app, argc, argv);
    return get(options);
}

} // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    std::signal(SIGINT, on_interrupt);
    std::signal(SIGTERM, on_interrupt);
    try {
        return run(argc, argv);
    } catch (const std::exception& error) {
        std::cerr << torrent::printable(error.what()) << '\n';
        return exit_failed;
    }
}
