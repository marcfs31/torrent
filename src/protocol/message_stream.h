#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QLocalSocket>
#include <QObject>

namespace torrent {

// Sends and receives JSON objects over a local socket, one per line.
class MessageStream : public QObject {
    Q_OBJECT

public:
    // Longer lines are treated as a broken connection.
    static constexpr qsizetype max_message = qsizetype{64} * 1024 * 1024;

    // Takes ownership of the socket.
    explicit MessageStream(QLocalSocket* socket, QObject* parent = nullptr);

    void send(const QJsonObject& message);
    // Sends what is left, then disconnects. Messages that already arrived are dropped.
    void close();
    [[nodiscard]] QLocalSocket& socket() const { return *socket_; }

signals:
    void received(const QJsonObject& message);
    // The other side sent something that is not a message, so the connection is of no more use.
    void broken();

private:
    void read_available();
    void drop();

    QLocalSocket* socket_;
    QByteArray buffer_;
    qsizetype searched_ = 0; // how much of the buffer is known to hold no line end
};

} // namespace torrent
