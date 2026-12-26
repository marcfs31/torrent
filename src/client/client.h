#pragma once

#include "protocol/types.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <functional>

namespace torrent {

class MessageStream;

// The connection to the background service, shared by the desktop app and the command line.
//
// Nothing here blocks. Each request takes a context object and a function that gets the result
// later, from the event loop. The function is not called once the context object is gone.
// If the connection is lost, every open request ends with the error `disconnected`.
//
//   auto* client = new torrent::Client(this);
//   connect(client, &torrent::Client::connected, this, [=, this] { client->subscribe(); });
//   connect(client, &torrent::Client::torrents_changed, this, &Window::update_rows);
//   client->open();
//
//   client->pause({id}, this, [this](const torrent::api::Result<torrent::api::Done>& result) {
//       if (!result) {
//           show_error(result.error().message);
//       }
//   });
class Client : public QObject {
    Q_OBJECT

public:
    template <class T> using Reply = std::function<void(const api::Result<T>&)>;
    using RequestId = qint64;

    struct Options {
        bool start_service = true; // start the service if it is not running
        QString data_folder = {};  // empty for the usual one
    };

    explicit Client(QObject* parent = nullptr);
    Client(Options options, QObject* parent);
    ~Client() override;

    // Connects, and ends with either connected() or disconnected(). It does not reconnect by
    // itself, so call this again after disconnected() to try once more.
    void open();
    void close();
    [[nodiscard]] bool is_connected() const { return phase_ == Phase::connected; }
    // Which service this is connected to.
    [[nodiscard]] const api::ServiceInfo& service() const { return service_; }

    // Starts the torrent signals below. The first is torrents_reset() with every torrent.
    RequestId subscribe();

    RequestId list(QObject* context, Reply<QList<api::Torrent>> reply);
    // Looks inside a magnet link, web link or .torrent file without adding it. A magnet link takes
    // as long as it takes to find peers, so offer the user a way to cancel() it.
    RequestId preview(const QString& source, const QStringList& peers, QObject* context,
                      Reply<api::Preview> reply);
    RequestId add(const api::AddRequest& request, QObject* context, Reply<api::Torrent> reply);
    // These apply to all the torrents or, if one does not exist, to none.
    RequestId pause(const QStringList& ids, QObject* context, Reply<api::Done> reply);
    RequestId resume(const QStringList& ids, QObject* context, Reply<api::Done> reply);
    RequestId remove(const QStringList& ids, bool delete_files, QObject* context,
                     Reply<api::Done> reply);
    // Reads the files back from disk and checks them again.
    RequestId recheck(const QStringList& ids, QObject* context, Reply<api::Done> reply);
    // Empty until the torrent's details are known.
    RequestId files(const QString& id, QObject* context, Reply<QList<api::File>> reply);
    RequestId set_wanted_files(const QString& id, const QList<int>& indexes, QObject* context,
                               Reply<api::Done> reply);
    RequestId peers(const QString& id, QObject* context, Reply<QList<api::Peer>> reply);
    RequestId settings(QObject* context, Reply<api::Settings> reply);
    // Returns the settings that are now in use.
    RequestId set_settings(const api::Settings& settings, QObject* context,
                           Reply<api::Settings> reply);
    // Moves a download to this place in the queue, where 0 is the first.
    RequestId move_in_queue(const QString& id, int position, QObject* context,
                            Reply<api::Done> reply);
    RequestId torrent_limits(const QString& id, QObject* context, Reply<api::TorrentLimits> reply);
    RequestId set_torrent_limits(const QString& id, const api::TorrentLimits& limits,
                                 QObject* context, Reply<api::TorrentLimits> reply);
    RequestId rules_status(QObject* context, Reply<api::RulesStatus> reply);
    // Saves everything and stops the service.
    RequestId shut_down(QObject* context, Reply<api::Done> reply);

    // Sends any request in docs/protocol.md.
    RequestId call(const QString& method, const QJsonObject& params, QObject* context,
                   Reply<QJsonObject> reply);
    // Ends a request early. Its function gets the error `cancelled`, unless the result was already
    // on its way.
    void cancel(RequestId id);

signals:
    void connected();
    // The connection ended or could not be made. Not sent after close().
    void disconnected(const torrent::api::Error& reason);

    void torrents_reset(const QList<torrent::api::Torrent>& torrents);
    // New torrents and torrents that changed, at most about once a second.
    void torrents_changed(const QList<torrent::api::Torrent>& torrents);
    void torrents_removed(const QStringList& ids);
    void settings_changed(const torrent::api::Settings& settings);
    // Not sent at the start, so ask for rules_status() after subscribe().
    void rules_status_changed(const torrent::api::RulesStatus& status);

private:
    enum class Phase { closed, connecting, greeting, replacing, connected };
    struct Pending {
        QPointer<QObject> context;
        Reply<QJsonObject> reply;
    };

    template <class T, class Read>
    RequestId call_for(const QString& method, const QJsonObject& params, QObject* context,
                       Reply<T> reply, Read read);
    RequestId call_for_done(const QString& method, const QJsonObject& params, QObject* context,
                            Reply<api::Done> reply);
    RequestId send(const QString& method, const QJsonObject& params, QObject* context,
                   Reply<QJsonObject> reply);
    void connect_socket();
    void socket_failed();
    bool start_service();
    void greet();
    void greeted(const api::Result<QJsonObject>& result);
    void received(const QJsonObject& message);
    void received_event(const QString& event, const QJsonObject& data);
    void end(const QString& message);
    void drop_stream();

    Options options_;
    Phase phase_ = Phase::closed;
    MessageStream* stream_ = nullptr;
    api::ServiceInfo service_;
    bool started_ = false; // whether open() already started a service
    QElapsedTimer opening_;
    QTimer retry_;
    QTimer deadline_;
    RequestId last_id_ = 0;
    QHash<RequestId, Pending> pending_;
};

} // namespace torrent
