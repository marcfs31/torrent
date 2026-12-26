#include "gui/update_check.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSettings>

#include <chrono>
#include <utility>

namespace torrent::gui {

namespace {

using namespace std::chrono_literals;

constexpr auto enabled_key = "updates/check";
constexpr auto checked_key = "updates/lastCheck";
constexpr auto latest_key = "updates/latest";
constexpr auto dismissed_key = "updates/dismissed";
constexpr qint64 day = 86400; // in seconds

} // namespace

std::optional<QVersionNumber> release_version(const QString& tag) {
    static const QRegularExpression pattern(
        QRegularExpression::anchoredPattern("v?([0-9]{1,6}\\.[0-9]{1,6}\\.[0-9]{1,6})"));
    const QRegularExpressionMatch match = pattern.match(tag);
    if (!match.hasMatch()) {
        return std::nullopt;
    }
    return QVersionNumber::fromString(match.captured(1));
}

QUrl download_page() {
    return QUrl("https://github.com/marcfs31/torrent/releases/latest");
}

bool looks_for_updates() {
    return QSettings().value(enabled_key, true).toBool();
}

void set_looks_for_updates(bool on) {
    QSettings().setValue(enabled_key, on);
}

UpdateCheck::UpdateCheck(QVersionNumber current, QUrl address, QObject* parent)
    : QObject(parent), current_(std::move(current)), address_(std::move(address)) {
    network_.setTransferTimeout(30000);
    connect(&timer_, &QTimer::timeout, this, &UpdateCheck::check_if_due);
}

// GitHub leaves drafts and prereleases out of this address.
QUrl UpdateCheck::default_address() {
    return QUrl("https://api.github.com/repos/marcfs31/torrent/releases/latest");
}

void UpdateCheck::start() {
    // An hour, so that a failed attempt or a sleeping computer does not cost a whole day.
    timer_.start(1h);
    const auto latest = release_version(QSettings().value(latest_key).toString());
    const auto dismissed = release_version(QSettings().value(dismissed_key).toString());
    if (looks_for_updates() && latest && *latest > current_ && latest != dismissed) {
        emit found(*latest);
    }
    check_if_due();
}

void UpdateCheck::check_now() {
    asked_ = true;
    send();
}

void UpdateCheck::dismiss(const QVersionNumber& version) {
    QSettings().setValue(dismissed_key, version.toString());
}

void UpdateCheck::check_if_due() {
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    const qint64 last = QSettings().value(checked_key, 0).toLongLong();
    // A time in the future means that the clock was changed.
    if (looks_for_updates() && (now - last >= day || last > now)) {
        send();
    }
}

void UpdateCheck::send() {
    if (reply_) {
        return; // the answer on its way serves both
    }
    QNetworkRequest request(address_);
    request.setHeader(QNetworkRequest::UserAgentHeader, "ForsTorrent/" + current_.toString());
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setRawHeader("X-GitHub-Api-Version", "2022-11-28");
    reply_ = network_.get(request);
    connect(reply_, &QNetworkReply::finished, this, [this, reply = reply_.data()] {
        reply_.clear();
        reply->deleteLater();
        finished(*reply);
    });
}

void UpdateCheck::finished(QNetworkReply& reply) {
    const bool asked = std::exchange(asked_, false);
    const int status = reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    // This is also the answer while nothing has been published.
    const bool none = status == 404;
    std::optional<QVersionNumber> latest;
    if (!none) {
        if (reply.error() != QNetworkReply::NoError) {
            if (asked) {
                emit failed(status != 0 ? tr("GitHub answered with error %1.").arg(status)
                                        : reply.errorString());
            }
            return;
        }
        latest = release_version(
            QJsonDocument::fromJson(reply.readAll()).object().value("tag_name").toString());
        if (!latest) {
            if (asked) {
                emit failed(tr("GitHub sent an answer that could not be read."));
            }
            return;
        }
    }
    QSettings settings;
    settings.setValue(checked_key, QDateTime::currentSecsSinceEpoch());
    settings.setValue(latest_key, latest ? latest->toString() : QString());
    if (latest && *latest > current_) {
        if (asked || release_version(settings.value(dismissed_key).toString()) != latest) {
            emit found(*latest);
        }
    } else if (asked) {
        emit up_to_date();
    }
}

} // namespace torrent::gui
