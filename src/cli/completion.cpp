#include "cli/completion.h"

#include "cli/common.h"
#include "cli/connection.h"
#include "completion_scripts.h"

#include <CLI/CLI.hpp>

#include <QTimer>

#include <algorithm>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <string_view>

namespace torrent::cli {

namespace {

const std::map<std::string, const char*>& scripts() {
    static const std::map<std::string, const char*> all{{"bash", bash_script},
                                                        {"zsh", zsh_script},
                                                        {"fish", fish_script},
                                                        {"powershell", powershell_script}};
    return all;
}

// The values to offer for an option or a positional argument, by its name.
const std::map<std::string, std::vector<std::string>>& known_values() {
    static const std::map<std::string, std::vector<std::string>> all{
        {"source", {":files"}},
        {"--output", {":folders"}},
        {"--folder", {":folders"}},
        {"--watch-folder", {":folders"}},
        {"--discovery", {"on", "off"}},
        {"--days", {"daily", "mon-fri", "sat,sun"}},
        {"place", {"top", "up", "down", "bottom"}},
        {"shell", {"bash", "zsh", "fish", "powershell"}},
    };
    return all;
}

bool takes_value(const CLI::Option& option) {
    return option.get_items_expected_max() > 0;
}

// "--files" for an option that also has a short name.
std::string long_name(const CLI::Option& option) {
    if (!option.get_lnames().empty()) {
        return "--" + option.get_lnames().front();
    }
    return option.get_snames().empty() ? option.get_name() : "-" + option.get_snames().front();
}

const CLI::Option* find_option(const CLI::App& command, const std::string& name) {
    for (const CLI::Option* const option : command.get_options()) {
        if (!option->get_positional() && option->check_name(name)) {
            return option;
        }
    }
    return nullptr;
}

// Follows the words that are already there.
struct Position {
    const CLI::App* command;
    const CLI::Option* open = nullptr; // still needs its value
    std::vector<std::string> arguments = {};
    bool only_arguments = false; // after "--"

    void pass(const std::string& word) {
        if (open != nullptr) {
            open = nullptr;
        } else if (!only_arguments && word == "--") {
            only_arguments = true;
        } else if (!only_arguments && word.size() > 1 && word.front() == '-') {
            const CLI::Option* const option = find_option(*command, word);
            if (option != nullptr && takes_value(*option)) {
                open = option;
            }
        } else if (const CLI::App* const next = subcommand(word)) {
            command = next;
        } else {
            arguments.push_back(word);
        }
    }

    [[nodiscard]] const CLI::App* subcommand(const std::string& name) const {
        if (!arguments.empty() || only_arguments) {
            return nullptr;
        }
        const auto all = command->get_subcommands([](const CLI::App*) { return true; });
        const auto found = std::find_if(all.begin(), all.end(), [&](const CLI::App* candidate) {
            return candidate->get_name() == name;
        });
        return found == all.end() ? nullptr : *found;
    }

    // The positional argument that comes next.
    [[nodiscard]] const CLI::Option* next_argument() const {
        std::size_t place = 0;
        for (const CLI::Option* const option : command->get_options()) {
            if (!option->get_positional()) {
                continue;
            }
            if (place == arguments.size() || option->get_items_expected_max() > 1) {
                return option;
            }
            ++place;
        }
        return nullptr;
    }
};

bool starts_with(std::string_view text, std::string_view start) {
    return text.substr(0, start.size()) == start;
}

} // namespace

std::vector<std::string> completions(const CLI::App& app, const std::string& word,
                                     const std::vector<std::string>& before,
                                     const std::function<QList<api::Torrent>()>& torrents) {
    Position position{&app};
    for (const std::string& passed : before) {
        position.pass(passed);
    }

    std::vector<std::string> found;
    const auto offer = [&](const std::string& value, const std::string& meaning) {
        if (starts_with(value, word)) {
            found.push_back(meaning.empty() ? value : value + '\t' + meaning);
        }
    };
    const auto offer_values = [&](const std::string& name, const std::string& in_front) {
        const auto known = known_values().find(name);
        if (known == known_values().end()) {
            return;
        }
        for (const std::string& value : known->second) {
            if (value.front() == ':') {
                found.push_back(value);
            } else {
                offer(in_front + value, "");
            }
        }
    };

    if (position.open != nullptr) {
        offer_values(long_name(*position.open), "");
        return found;
    }
    if (!position.only_arguments && starts_with(word, "-")) {
        const auto equals = word.find('=');
        if (equals != std::string::npos) {
            const CLI::Option* const option =
                find_option(*position.command, word.substr(0, equals));
            if (option != nullptr && takes_value(*option)) {
                offer_values(long_name(*option), word.substr(0, equals + 1));
            }
            return found;
        }
        for (const CLI::Option* const option : position.command->get_options()) {
            if (!option->get_positional()) {
                offer(long_name(*option), option->get_description());
            }
        }
        return found;
    }

    if (position.arguments.empty() && !position.only_arguments) {
        for (const CLI::App* const command :
             position.command->get_subcommands([](const CLI::App*) { return true; })) {
            offer(command->get_name(), command->get_description());
        }
    }
    const CLI::Option* const argument = position.next_argument();
    if (argument == nullptr) {
        return found;
    }
    if (argument->get_name() != "id") {
        offer_values(argument->get_name(), "");
        return found;
    }
    for (const api::Torrent& torrent : torrents()) {
        const std::string id = torrent.id.left(short_id).toStdString();
        const auto& typed = position.arguments;
        if (std::find(typed.begin(), typed.end(), id) == typed.end()) {
            offer(id, name_of(torrent));
        }
    }
    return found;
}

int complete(const CLI::App& app, const std::vector<std::string>& arguments) {
    // Never starts the service, and does not keep the person waiting for one that hangs.
    QTimer::singleShot(2000, [] { std::_Exit(1); });
    const auto torrents = [] {
        Client client({.start_service = false, .data_folder = {}}, nullptr);
        QList<api::Torrent> list;
        if (Connection::try_open(client)) {
            QEventLoop loop;
            client.list(&client, [&](const api::Result<QList<api::Torrent>>& result) {
                if (result) {
                    list = newest_last(*result);
                }
                loop.quit();
            });
            loop.exec();
        }
        return list;
    };
    const std::string word = arguments.front().substr(starts_with(arguments.front(), "=") ? 1 : 0);
    for (const std::string& line :
         completions(app, word, {arguments.begin() + 1, arguments.end()}, torrents)) {
        std::cout << line << '\n';
    }
    return 0;
}

void add_completion_command(CLI::App& app, std::function<int()>& action) {
    CLI::App* const to =
        app.add_subcommand("completion", "Print a script that lets a shell complete this command");
    to->group("Setup");
    const auto shell = std::make_shared<std::string>();
    to->add_option("shell", *shell, "bash, zsh, fish or powershell")
        ->required()
        ->check(CLI::IsMember({"bash", "zsh", "fish", "powershell"}));
    to->callback([&action, shell] {
        action = [shell] {
            std::cout << scripts().at(*shell);
            return 0;
        };
    });
}

} // namespace torrent::cli
