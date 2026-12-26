#include "website.h"

#include <catch2/catch_test_macros.hpp>

#include <QTcpServer>
#include <QTcpSocket>

#include <utility>

Website::Website(QMap<QByteArray, Page> pages)
    : pages_(std::move(pages)), thread_(QThread::create([this] { serve(); })) {
    thread_->start();
    while (port_ == 0) {
        QThread::msleep(1);
    }
    REQUIRE(port_ > 0);
}

Website::~Website() {
    thread_->requestInterruption();
    thread_->wait();
}

void Website::serve() {
    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost)) {
        port_ = -1;
        return;
    }
    port_ = server.serverPort();
    while (!QThread::currentThread()->isInterruptionRequested()) {
        if (!server.waitForNewConnection(20)) {
            continue;
        }
        QTcpSocket* const socket = server.nextPendingConnection();
        QByteArray request;
        while (!request.contains("\r\n\r\n") && socket->waitForReadyRead(5000)) {
            request += socket->readAll();
        }
        ++requests_;
        const Page page = pages_.value(request.split(' ').value(1), {"Not here", "404 Not Found"});
        if (page.silent) {
            continue; // the server closes it at the end
        }
        QByteArray answer = "HTTP/1.1 " + page.status +
                            "\r\nContent-Length: " + QByteArray::number(page.body.size()) +
                            "\r\nConnection: close\r\n";
        if (!page.location.isEmpty()) {
            answer += "Location: " + page.location + "\r\n";
        }
        socket->write(answer + "\r\n" + page.body);
        while (socket->bytesToWrite() > 0 && socket->waitForBytesWritten(5000)) {
        }
        socket->disconnectFromHost();
        delete socket;
    }
}
