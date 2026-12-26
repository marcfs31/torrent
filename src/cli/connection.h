#pragma once

#include "client/client.h"

#include <QEventLoop>

#include <optional>
#include <stdexcept>

namespace torrent::cli {

// Lets a command wait for the answers of the background service, one after the other.
class Connection {
public:
    // Connects, and starts the service if it is not running. Throws std::runtime_error.
    explicit Connection(const Client::Options& options = {});

    // Connects only to a service that is running. Returns false if there is none.
    static bool try_open(Client& client);

    // Runs `start` with a function to pass to the client, and returns what that receives.
    // Throws std::runtime_error with the message of the service.
    //
    //   const auto files = connection.wait<QList<api::File>>(
    //       [&](auto reply) { connection.client().files(id, &connection.client(), reply); });
    template <class T, class Start> T wait(Start start) {
        std::optional<api::Result<T>> result;
        QEventLoop loop;
        start(Client::Reply<T>([&](const api::Result<T>& answer) {
            result.emplace(answer);
            loop.quit();
        }));
        if (!result) {
            loop.exec();
        }
        if (!result) {
            throw std::runtime_error("The command was interrupted.");
        }
        if (!*result) {
            throw std::runtime_error(result->error().message.toStdString());
        }
        return **result;
    }

    [[nodiscard]] Client& client() { return client_; }

private:
    Client client_;
};

} // namespace torrent::cli
