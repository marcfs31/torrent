#include "cli/completion.h"
#include "cli/get.h"
#include "cli/manage.h"
#include "engine/engine.h"
#include "engine/text.h"

#include <CLI/CLI.hpp>

#include <QCoreApplication>

#include <exception>
#include <functional>
#include <iostream>
#include <string_view>

#ifdef _WIN32
#include <windows.h>
#endif

namespace {

int run(int argc, char** argv) {
    const QCoreApplication qt(argc, argv);
    CLI::App app("Downloads torrents.", "torrent");
    argv = app.ensure_utf8(argv);
    app.set_version_flag("--version", "torrent " TORRENT_APP_VERSION " (libtorrent " +
                                          torrent::Engine::library_version() + ")");
    app.require_subcommand(1);

    std::function<int()> action;
    torrent::cli::add_manage_commands(app, action);
    torrent::cli::add_rules_commands(app, action);

    torrent::cli::GetOptions options;
    CLI::App* const get_command =
        app.add_subcommand("get", "Download a torrent without the background service, then exit");
    get_command->group("One download");
    get_command->add_option("source", options.source, "Magnet link, web link or .torrent file")
        ->required();
    get_command->add_option("-o,--output", options.folder, "Folder to save to")
        ->capture_default_str();
    get_command->add_flag("--verify", options.verify,
                          "Read the finished files back from disk and check them again");
    get_command->add_option("--peer", options.peers, "Also connect to this peer (address:port)")
        ->allow_extra_args(false);
    get_command->add_flag("--no-discovery", options.no_discovery,
                          "Use only trackers and --peer to find peers");
    get_command->callback([&] { action = [&] { return torrent::cli::get(options); }; });

    torrent::cli::add_completion_command(app, action);

    if (argc > 2 && argv[1] == std::string_view(torrent::cli::complete_command)) {
        return torrent::cli::complete(app, {argv + 2, argv + argc});
    }
    CLI11_PARSE(app, argc, argv);
    return action();
}

} // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    try {
        return run(argc, argv);
    } catch (const std::exception& error) {
        std::cerr << torrent::printable(error.what()) << '\n';
        return 1;
    }
}
