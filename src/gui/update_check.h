#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QUrl>
#include <QVersionNumber>

#include <optional>

class QNetworkReply;

namespace torrent::gui {

// The version in a release tag such as "v1.2.3". Nothing for any other text.
std::optional<QVersionNumber> release_version(const QString& tag);

// The page where people download the newest version.
QUrl download_page();

// Whether to look for new versions without being asked.
bool looks_for_updates();
void set_looks_for_updates(bool on);

// Asks GitHub whether a newer version has been published. It never downloads or installs one.
class UpdateCheck : public QObject {
    Q_OBJECT

public:
    explicit UpdateCheck(QVersionNumber current, QUrl address = default_address(),
                         QObject* parent = nullptr);

    [[nodiscard]] static QUrl default_address();

    // Looks once a day from now on, while the setting allows it.
    void start();
    // Looks now, whatever the setting says. Always answers with one of the signals.
    void check_now();
    // Stops found() for this version, except as an answer to check_now().
    static void dismiss(const QVersionNumber& version);

signals:
    void found(const QVersionNumber& version);
    // These two only answer check_now().
    void up_to_date();
    void failed(const QString& reason);

private:
    void check_if_due();
    void send();
    void finished(QNetworkReply& reply);

    QVersionNumber current_;
    QUrl address_;
    QNetworkAccessManager network_;
    QPointer<QNetworkReply> reply_;
    QTimer timer_;
    bool asked_ = false; // a person is waiting for the answer
};

} // namespace torrent::gui
