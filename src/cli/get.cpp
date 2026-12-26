#include "cli/get.h"

#include "cli/terminal.h"
#include "engine/engine.h"
#include "engine/text.h"
#include "web/web_link.h"

#include <QEventLoop>
#include <QNetworkAccessManager>

#include <chrono>
#include <csignal>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace torrent::cli {

namespace {

using Clock = std::chrono::steady_clock;

constexpr int exit_failed = 1;
constexpr int exit_interrupted = 130;

volatile std::sig_atomic_t interrupted = 0;

extern "C" void on_interrupt(int /*signal*/) {
    interrupted = 1;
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
        return percent + " of " + format_bytes(status.total_bytes) + ", " +
               format_bytes(status.download_rate) + "/s down, " + format_bytes(status.upload_rate) +
               "/s up, " + peers;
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
    bool terminal_ = use_terminal(Stream::error);
    bool shown_ = false;
    Clock::time_point last_;
};

// Follows a torrent until it is finished, fails or the user stops it.
Status follow(const Engine& engine, const Engine::Id& id, Progress& progress) {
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

// Downloads the .torrent file if the source is a web link. Throws std::runtime_error.
Engine::Source open_source(const std::string& source) {
    const QString link = QString::fromStdString(source);
    if (!is_web_link(link)) {
        return source;
    }
    QNetworkAccessManager network;
    WebDownload download(network, link);
    QEventLoop loop;
    WebTorrent result;
    QString problem;
    QObject::connect(&download, &WebDownload::finished, &loop, [&](const WebTorrent& torrent) {
        result = torrent;
        loop.quit();
    });
    QObject::connect(&download, &WebDownload::failed, &loop, [&](const QString& reason) {
        problem = reason;
        loop.quit();
    });
    loop.exec();
    if (!problem.isEmpty()) {
        throw std::runtime_error(problem.toStdString());
    }
    if (!result.magnet.isEmpty()) {
        return result.magnet.toStdString();
    }
    return std::vector<char>(result.file.cbegin(), result.file.cend());
}

int stopped(const Status& status) {
    if (status.state == State::failed) {
        std::cerr << "The download failed: " << printable(status.error) << '\n';
        return exit_failed;
    }
    std::cerr << "Stopped. Run the same command again to continue.\n";
    return exit_interrupted;
}

} // namespace

int get(const GetOptions& options) {
    // First, because the event loop would not notice the signals below.
    const Engine::Source source = open_source(options.source);
    std::signal(SIGINT, on_interrupt);
    std::signal(SIGTERM, on_interrupt);
    EngineOptions engine_options;
    engine_options.discovery = !options.no_discovery;
    Engine engine(engine_options);

    const std::u8string folder(options.folder.begin(), options.folder.end());
    const Engine::Id id = engine.add(source, {.folder = folder, .peers = options.peers});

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
    std::cout << "Downloaded " << printable(status.name) << " (" << format_bytes(status.total_bytes)
              << ")\n";
    return 0;
}

} // namespace torrent::cli
