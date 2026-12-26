#include "web/web_link.h"

#include <QNetworkReply>
#include <QNetworkRequest>

#include <chrono>

using namespace std::chrono_literals;

namespace torrent {

namespace {

constexpr qsizetype largest_file = 10'000'000; // the same limit as for files on disk
constexpr int most_forwards = 10;
constexpr auto longest_silence = 30s;

bool has_scheme(const QUrl& url, const char* scheme) {
    return url.scheme() == QLatin1String(scheme); // QUrl makes it lowercase
}

} // namespace

bool is_web_link(const QString& text) {
    return text.startsWith(QLatin1String("http://"), Qt::CaseInsensitive) ||
           text.startsWith(QLatin1String("https://"), Qt::CaseInsensitive);
}

WebDownload::WebDownload(QNetworkAccessManager& network, const QString& link, QObject* parent)
    : QObject(parent), network_(network) {
    // Queued, so that nobody misses a signal.
    QMetaObject::invokeMethod(this, [this, link] { send(QUrl(link)); }, Qt::QueuedConnection);
}

WebDownload::~WebDownload() {
    drop_reply();
}

void WebDownload::send(const QUrl& address) {
    if (!address.isValid() || address.host().isEmpty()) {
        fail("The web link is not valid.");
        return;
    }
    QNetworkRequest request(address);
    request.setHeader(QNetworkRequest::UserAgentHeader, "ForsTorrent/" TORRENT_APP_VERSION);
    // Qt does not follow links to a magnet link, so forward() does it.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(
        static_cast<int>(std::chrono::milliseconds(longest_silence).count()));
    data_.clear();
    reply_ = network_.get(request);
    connect(reply_, &QNetworkReply::readyRead, this, &WebDownload::read);
    connect(reply_, &QNetworkReply::finished, this, &WebDownload::answered);
}

void WebDownload::read() {
    data_ += reply_->readAll();
    if (data_.size() > largest_file) {
        fail("The file behind this link is too large to be a .torrent file.");
    }
}

void WebDownload::answered() {
    const int status = reply_->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray location = reply_->rawHeader("Location");
    if (status >= 300 && status < 400 && !location.isEmpty()) {
        forward(location);
        return;
    }
    if (status == 401 || status == 403) {
        fail(
            QString("The website refused access (error %1). If you need to sign in there, download "
                    "the .torrent file in your browser.")
                .arg(status));
        return;
    }
    if (status >= 400) {
        fail(QString("The website answered with error %1.").arg(status));
        return;
    }
    if (reply_->error() == QNetworkReply::OperationCanceledError ||
        reply_->error() == QNetworkReply::TimeoutError) {
        fail("The website took too long to answer.");
        return;
    }
    if (reply_->error() != QNetworkReply::NoError) {
        fail("Could not download the .torrent file: " + reply_->errorString());
        return;
    }
    read();
    if (!reply_) {
        return; // too large
    }
    drop_reply();
    // Every .torrent file starts with this letter, and no web page does.
    if (!data_.startsWith('d')) {
        fail("This link does not lead to a .torrent file. Open it in your browser and download the "
             "file there.");
        return;
    }
    emit finished({data_, {}});
}

void WebDownload::forward(const QByteArray& location) {
    const QUrl from = reply_->url();
    drop_reply();
    const QUrl to = from.resolved(QUrl::fromEncoded(location));
    if (has_scheme(to, "magnet")) {
        emit finished({{}, QString::fromUtf8(location)});
        return;
    }
    if (++forwards_ > most_forwards) {
        fail("The website forwards this link too many times.");
        return;
    }
    if (!has_scheme(to, "https") && !(has_scheme(to, "http") && has_scheme(from, "http"))) {
        fail("The website forwards this link to an address that is not secure.");
        return;
    }
    send(to);
}

void WebDownload::drop_reply() {
    if (reply_) {
        reply_->disconnect(this);
        reply_->abort();
        reply_->deleteLater();
        reply_.clear();
    }
}

void WebDownload::fail(const QString& reason) {
    drop_reply();
    emit failed(reason);
}

} // namespace torrent
