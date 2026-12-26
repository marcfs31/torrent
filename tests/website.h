#pragma once

#include <QByteArray>
#include <QMap>
#include <QString>
#include <QThread>

#include <atomic>
#include <memory>

// A website on this computer. It runs in its own thread, so a test can wait for a program that
// uses it.
class Website {
public:
    struct Page {
        QByteArray body;
        QByteArray status = "200 OK";
        QByteArray location = {}; // where it forwards to
        bool silent = false;      // never answers
    };

    // The keys are paths, such as "/sample.torrent".
    explicit Website(QMap<QByteArray, Page> pages);
    ~Website();
    Website(const Website&) = delete;
    Website& operator=(const Website&) = delete;

    [[nodiscard]] QString link(const QString& path) const {
        return QString("http://127.0.0.1:%1%2").arg(port_.load()).arg(path);
    }
    [[nodiscard]] int requests() const { return requests_; }

private:
    void serve();

    QMap<QByteArray, Page> pages_;
    std::atomic<int> port_ = 0;
    std::atomic<int> requests_ = 0;
    std::unique_ptr<QThread> thread_;
};
