#include "protocol/message_stream.h"

#include <QJsonDocument>
#include <QPointer>

namespace torrent {

MessageStream::MessageStream(QLocalSocket* socket, QObject* parent)
    : QObject(parent), socket_(socket) {
    socket_->setParent(this);
    connect(socket_, &QLocalSocket::readyRead, this, &MessageStream::read_available);
}

void MessageStream::send(const QJsonObject& message) {
    if (socket_->state() == QLocalSocket::ConnectedState) {
        // Compact JSON escapes line breaks inside text, so the only one is the end of the message.
        socket_->write(QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n');
    }
}

void MessageStream::close() {
    buffer_.clear();
    searched_ = 0;
    socket_->flush();
    socket_->disconnectFromServer();
}

void MessageStream::read_available() {
    buffer_ += socket_->readAll();

    // A handler can run its own event loop, which calls this again, or it can delete this stream.
    // So each message leaves the buffer before it is handled.
    const QPointer<MessageStream> alive(this);
    while (alive) {
        const qsizetype end = buffer_.indexOf('\n', searched_);
        if (end < 0) {
            searched_ = buffer_.size();
            if (searched_ > max_message) {
                drop();
            }
            return;
        }
        const QByteArray line = buffer_.left(end);
        buffer_.remove(0, end + 1);
        searched_ = 0;

        QJsonParseError error{};
        const auto document = QJsonDocument::fromJson(line, &error);
        if (error.error != QJsonParseError::NoError || !document.isObject()) {
            drop();
            return;
        }
        emit received(document.object());
    }
}

void MessageStream::drop() {
    buffer_.clear();
    searched_ = 0;
    emit broken();
}

} // namespace torrent
