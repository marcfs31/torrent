#include "gui/single_instance.h"

#include "protocol/location.h"
#include "protocol/message_stream.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalSocket>

#include <utility>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace torrent::gui {

namespace {

// Longer than the app takes to stop.
constexpr int patience = 20'000;

QString socket_for(const QString& data_folder) {
    return socket_name(data_folder, "desktop");
}

// True once the other copy confirms that it got the message.
bool deliver(const QString& name, const QJsonObject& message) {
    QLocalSocket socket;
    socket.connectToServer(name);
    if (!socket.waitForConnected(1000)) {
        return false;
    }
#ifdef Q_OS_WIN
    // Otherwise Windows only flashes the other copy's button in the taskbar.
    AllowSetForegroundWindow(ASFW_ANY);
#endif
    socket.write(QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n');
    return socket.waitForReadyRead(5000);
}

} // namespace

SingleInstance::SingleInstance(QString data_folder, QObject* parent)
    : QObject(parent), data_folder_(std::move(data_folder)), lock_(data_folder_ + "/desktop.lock") {
    lock_.setStaleLockTime(0); // only stale when its process is gone
    server_.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&server_, &QLocalServer::newConnection, this, &SingleInstance::accept);
}

SingleInstance::Outcome SingleInstance::open(const QStringList& sources) {
    const Outcome outcome = start({{"sources", QJsonArray::fromStringList(sources)}});
    if (outcome == Outcome::first) {
        listen();
    }
    return outcome;
}

SingleInstance::Outcome SingleInstance::quit_other() {
    const Outcome outcome = start({{"quit", true}});
    if (outcome == Outcome::handed_over && !lock_.tryLock(patience)) {
        return Outcome::failed;
    }
    return outcome;
}

SingleInstance::Outcome SingleInstance::start(const QJsonObject& message) {
    // Without the folder the app still runs, and says that it cannot reach the service.
    if (!create_data_folder(data_folder_)) {
        return Outcome::first;
    }
    QElapsedTimer waited;
    waited.start();
    do {
        if (lock_.tryLock(100) || lock_.error() != QLockFile::LockFailedError) {
            return Outcome::first;
        }
        if (deliver(socket_for(data_folder_), message)) {
            return Outcome::handed_over;
        }
    } while (waited.elapsed() < patience);
    return Outcome::failed;
}

void SingleInstance::listen() {
    // This copy holds the lock, so a socket that is still there is a leftover.
    const QString name = socket_for(data_folder_);
    QLocalServer::removeServer(name);
    if (!server_.listen(name)) {
        qWarning("Could not listen for other copies: %s", qPrintable(server_.errorString()));
    }
}

void SingleInstance::stop_listening() {
    server_.close();
}

void SingleInstance::accept() {
    while (QLocalSocket* const socket = server_.nextPendingConnection()) {
        auto* const stream = new MessageStream(socket, this);
        connect(socket, &QLocalSocket::disconnected, stream, &QObject::deleteLater);
        connect(stream, &MessageStream::broken, stream, &QObject::deleteLater);
        connect(stream, &MessageStream::received, this, [this, stream](const QJsonObject& message) {
            stream->send({});
            if (message.value("quit").toBool()) {
                emit quit_requested();
                return;
            }
            QStringList sources;
            for (const auto& source : message.value("sources").toArray()) {
                sources << source.toString();
            }
            emit opened(sources);
        });
    }
}

} // namespace torrent::gui
