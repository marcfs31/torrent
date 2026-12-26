#pragma once

#include <QByteArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUrl>

class QNetworkReply;

namespace torrent {

// Whether this starts like the address of something on a website.
bool is_web_link(const QString& text);

// What a web link leads to. Only one of the two is set.
struct WebTorrent {
    QByteArray file; // the contents of a .torrent file, not checked any further
    QString magnet;  // some websites forward to a magnet link instead
};

// Downloads the .torrent file that a web link leads to. Ends with either finished() or failed(),
// from the event loop. Deleting it stops the download.
class WebDownload : public QObject {
    Q_OBJECT

public:
    WebDownload(QNetworkAccessManager& network, const QString& link, QObject* parent = nullptr);
    ~WebDownload() override;

signals:
    void finished(const torrent::WebTorrent& result);
    void failed(const QString& reason);

private:
    void send(const QUrl& address);
    void read();
    void answered();
    void forward(const QByteArray& location);
    void drop_reply();
    void fail(const QString& reason);

    QNetworkAccessManager& network_;
    QPointer<QNetworkReply> reply_;
    QByteArray data_;
    int forwards_ = 0;
};

} // namespace torrent
