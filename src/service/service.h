#pragma once

#include "engine/engine.h"
#include "engine/rules.h"
#include "engine/watched_folder.h"
#include "protocol/types.h"
#include "service/database.h"
#include "web/web_link.h"

#include <QElapsedTimer>
#include <QHash>
#include <QLocalServer>
#include <QMap>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <functional>
#include <optional>
#include <stdexcept>

namespace torrent {

class MessageStream;

// Owns the torrents and answers the clients. See docs/protocol.md.
class Service : public QObject {
    Q_OBJECT

public:
    // Loads the torrents of the last run. Throws DatabaseError.
    explicit Service(const QString& data_folder, QObject* parent = nullptr);
    ~Service() override;

    // Starts to accept clients. False if that is not possible.
    bool listen();

    // Saves everything, then sends stopped().
    void stop();

signals:
    void stopped();

private:
    struct Client {
        bool greeted = false;
        bool matches = false; // speaks the same protocol version
        bool subscribed = false;
    };
    // A request that gets its answer now or later. The client may be gone by then.
    struct Request {
        QPointer<MessageStream> client;
        qint64 id = 0;
    };
    // Answers either at once by returning, or later through answer().
    using Handler = std::function<void(const Request&, const QJsonObject&)>;

    struct Removal {
        Request request;
        QStringList waiting; // for these torrents
        QStringList problems;
    };

    // A torrent that came from a web link.
    struct Fetched {
        QString link;
        Engine::Source source;
        QElapsedTimer age;
    };

    void add_handlers();
    void accept();
    void received(MessageStream* client, const QJsonObject& message);
    void dropped(MessageStream* client);
    static void answer(const Request& request, const QJsonObject& result);
    // Runs a part of a request, and refuses the request if that throws.
    static void attempt(const Request& request, const std::function<void()>& part);
    static void refuse(const Request& request, const api::Error& error);
    void send_event(const QString& event, const QJsonObject& data);

    void hello(const Request& request, const QJsonObject& params);
    // Downloads the .torrent file of a web link, then goes on with what it holds.
    void fetch(const Request& request, const QString& link,
               const std::function<void(const Engine::Source&)>& next);
    void remember(const QString& link, const Engine::Source& source);
    void preview(const Request& request, const QJsonObject& params);
    void open_preview(const Request& request, const Engine::Source& source,
                      const QStringList& peers);
    void add(const Request& request, const QJsonObject& params);
    void remove(const Request& request, const QJsonObject& params);
    void set_settings(const Request& request, const QJsonObject& params);
    void cancel(const Request& request, const QJsonObject& params);

    [[nodiscard]] QStringList read_ids(const QJsonObject& params) const;
    [[nodiscard]] std::string read_id(const QJsonObject& params) const;

    void load_torrents();
    void store_rules(const Engine::Id& id);
    void store_queue();
    void set_torrent_limits(const Request& request, const QJsonObject& params);
    [[nodiscard]] api::TorrentLimits torrent_limits(const Engine::Id& id) const;
    // Takes over the settings that the rules use.
    void change_rules();
    // Does what the rules ask for at this moment.
    void apply_rules();
    void check_watched_folder();
    void add_watched(WatchedFolder& watched, const std::filesystem::path& file);
    void set_rules_status(const api::RulesStatus& status);

    void handle_events();
    void got_details(const QString& id);
    void removed(const QString& id, const QString& problem);
    // Tells the subscribed clients what is new compared to the last time.
    void publish(const std::vector<std::pair<Engine::Id, Status>>& statuses);
    void finish_stopping();

    // Drops the downloads and previews that match, and stops looking for details nobody waits for.
    void drop_waiting(const std::function<bool(const Request&)>& matches);

    QString data_folder_;
    Database database_;
    api::Settings settings_;
    Engine engine_;
    RuleRunner rules_{engine_};
    api::RulesStatus rules_status_;
    std::optional<WatchedFolder> watched_;
    QMap<QString, QString> watched_problems_; // by path of the file
    QLocalServer server_;
    QHash<QString, Handler> handlers_;
    QHash<MessageStream*, Client> clients_;
    QMultiHash<QString, Request> previews_; // by torrent id
    QNetworkAccessManager network_;
    QHash<WebDownload*, Request> downloads_;
    // From recent previews, so that adding the link gets the same files, and works for links that
    // can only be used once.
    QList<Fetched> fetched_;
    QList<Removal> removals_;
    QMap<QString, api::Torrent> published_;
    QTimer refresh_timer_;
    QTimer save_timer_;
    QTimer rules_timer_;
    QTimer stop_timer_;
    bool stopping_ = false;
    bool stopped_ = false;
    QList<Request> stop_requests_;
};

} // namespace torrent
