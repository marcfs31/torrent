#include "cli/connection.h"

namespace torrent::cli {

namespace {

// Returns why it failed, or an empty text.
QString open(Client& client) {
    QEventLoop loop;
    QString problem;
    QObject::connect(&client, &Client::connected, &loop, &QEventLoop::quit);
    QObject::connect(&client, &Client::disconnected, &loop, [&](const api::Error& reason) {
        problem = reason.message;
        loop.quit();
    });
    client.open();
    loop.exec();
    if (problem.isEmpty() && !client.is_connected()) {
        return "Could not connect to the background service.";
    }
    return problem;
}

} // namespace

Connection::Connection(const Client::Options& options) : client_(options, nullptr) {
    const QString problem = open(client_);
    if (!problem.isEmpty()) {
        throw std::runtime_error(problem.toStdString());
    }
}

bool Connection::try_open(Client& client) {
    return open(client).isEmpty();
}

} // namespace torrent::cli
