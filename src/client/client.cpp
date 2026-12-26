#include "client/client.h"

#include "protocol/json.h"
#include "protocol/location.h"
#include "protocol/message_stream.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QLocalSocket>
#include <QProcess>

#include <chrono>
#include <utility>

using namespace std::chrono_literals;

namespace torrent {

namespace {

// How long to wait for a service that is starting or stopping.
constexpr auto open_timeout = 20s;

QString service_program() {
    QString chosen = qEnvironmentVariable("TORRENT_SERVICE");
    if (!chosen.isEmpty()) {
        return chosen;
    }
#ifdef Q_OS_WIN
    const QString name = "torrent-service.exe";
#else
    const QString name = "torrent-service";
#endif
    // The command line may be started through a link in another folder.
    const QDir folder =
        QFileInfo(QFileInfo(QCoreApplication::applicationFilePath()).canonicalFilePath()).dir();
    // Next to this program, or for the macOS app in its Helpers folder or next to the bundle.
    for (const char* const place : {"", "../Helpers/", "../../../"}) {
        const QFileInfo file(folder.filePath(QLatin1String(place) + name));
        if (file.isExecutable()) {
            return file.canonicalFilePath();
        }
    }
    return {};
}

template <class T, class Read>
api::Result<T> convert(const api::Result<QJsonObject>& result, Read read) {
    if (!result) {
        return result.error();
    }
    try {
        return read(*result);
    } catch (const api::JsonError& error) {
        return api::Error{api::Error::Code::failed, QString::fromUtf8(error.what())};
    }
}

QJsonObject with_ids(const QStringList& ids) {
    return {{"ids", QJsonArray::fromStringList(ids)}};
}

} // namespace

Client::Client(QObject* parent) : Client(Options{}, parent) {}

Client::Client(Options options, QObject* parent) : QObject(parent), options_(std::move(options)) {
    if (options_.data_folder.isEmpty()) {
        options_.data_folder = data_folder();
    }
    retry_.setSingleShot(true);
    connect(&retry_, &QTimer::timeout, this, &Client::connect_socket);
    deadline_.setSingleShot(true);
    connect(&deadline_, &QTimer::timeout, this, [this] {
        end(tr("The background service did not respond. %1 may say why.")
                .arg(QDir::toNativeSeparators(options_.data_folder + "/service.log")));
    });
}

Client::~Client() = default;

void Client::open() {
    if (phase_ != Phase::closed) {
        return;
    }
    phase_ = Phase::connecting;
    started_ = false;
    deadline_.start(open_timeout);
    // From the event loop, so that no signal is sent before this returns.
    retry_.start(0);
}

void Client::close() {
    phase_ = Phase::closed;
    retry_.stop();
    deadline_.stop();
    drop_stream();
}

void Client::connect_socket() {
    drop_stream();
    auto* const socket = new QLocalSocket;
    stream_ = new MessageStream(socket, this);
    connect(socket, &QLocalSocket::connected, this, &Client::greet);
    // Queued, because the socket may report a failure from inside connectToServer().
    connect(socket, &QLocalSocket::errorOccurred, this, &Client::socket_failed,
            Qt::QueuedConnection);
    connect(socket, &QLocalSocket::disconnected, this, &Client::socket_failed,
            Qt::QueuedConnection);
    connect(stream_, &MessageStream::received, this, &Client::received);
    connect(stream_, &MessageStream::broken, this,
            [this] { end(tr("The background service sent something unexpected.")); });
    socket->connectToServer(socket_name(options_.data_folder));
}

void Client::socket_failed() {
    // A queued signal can arrive from a socket that was already replaced.
    if (stream_ == nullptr || stream_->socket().state() == QLocalSocket::ConnectedState ||
        stream_->socket().state() == QLocalSocket::ConnectingState) {
        return;
    }
    if (phase_ == Phase::connected) {
        end(tr("The background service stopped."));
        return;
    }
    if (phase_ == Phase::closed) {
        return;
    }
    // Not running yet, or an older service is on its way out.
    phase_ = Phase::connecting;
    if (!started_) {
        if (!options_.start_service) {
            end(tr("The background service is not running."));
            return;
        }
        if (!start_service()) {
            end(tr("Could not start the background service. Installing the app again may help."));
            return;
        }
        started_ = true;
    }
    drop_stream();
    retry_.start(50ms);
}

bool Client::start_service() {
    const QString program = service_program();
    if (program.isEmpty() || !create_data_folder(options_.data_folder)) {
        return false;
    }
    QProcess process;
    process.setProgram(program);
    process.setArguments({"--data-folder", options_.data_folder});
    // The service outlives this program, so it must not hold on to its folder or its output.
    process.setWorkingDirectory(options_.data_folder);
    process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    return process.startDetached();
}

void Client::greet() {
    phase_ = Phase::greeting;
    send("hello", {{"protocol", api::protocol_version}, {"version", TORRENT_APP_VERSION}}, this,
         [this](const api::Result<QJsonObject>& result) { greeted(result); });
}

void Client::greeted(const api::Result<QJsonObject>& result) {
    if (!result) {
        // Losing the connection here is handled by socket_failed().
        if (result.error().code != api::Error::Code::disconnected) {
            end(result.error().message);
        }
        return;
    }
    try {
        service_ = api::parse<api::ServiceInfo>(*result);
    } catch (const api::JsonError&) {
        end(tr("The background service sent something unexpected."));
        return;
    }
    if (service_.protocol > api::protocol_version ||
        (service_.protocol < api::protocol_version && !options_.start_service)) {
        end(tr("The background service is version %1, which does not match this program.")
                .arg(service_.version));
        return;
    }
    if (service_.protocol < api::protocol_version) {
        // Left running from before an update. Stop it, then start the one that came with this
        // program once the connection closes.
        phase_ = Phase::replacing;
        send("shutdown", {}, this, [](const api::Result<QJsonObject>&) {});
        return;
    }
    deadline_.stop();
    phase_ = Phase::connected;
    emit connected();
}

void Client::received(const QJsonObject& message) {
    try {
        QString event;
        api::read(message, "event", event);
        if (!event.isEmpty()) {
            received_event(event, message.value("data").toObject());
            return;
        }
        RequestId id = 0;
        api::read(message, "id", id);
        const auto found = pending_.find(id);
        if (found == pending_.end()) {
            return; // cancelled
        }
        const Pending pending = *found;
        pending_.erase(found);
        if (!pending.context) {
            return;
        }
        if (message.contains("error")) {
            pending.reply(api::parse<api::Error>(message.value("error").toObject()));
        } else {
            pending.reply(message.value("result").toObject());
        }
    } catch (const api::JsonError&) {
        end(tr("The background service sent something unexpected."));
    }
}

void Client::received_event(const QString& event, const QJsonObject& data) {
    if (event == "torrents_changed") {
        QList<api::Torrent> torrents;
        api::read(data, "torrents", torrents);
        emit torrents_changed(torrents);
    } else if (event == "torrents_removed") {
        QStringList ids;
        api::read(data, "ids", ids);
        emit torrents_removed(ids);
    } else if (event == "settings_changed") {
        emit settings_changed(api::parse<api::Settings>(data));
    } else if (event == "rules_status_changed") {
        emit rules_status_changed(api::parse<api::RulesStatus>(data));
    }
}

void Client::end(const QString& message) {
    const QPointer<Client> alive(this);
    close();
    if (alive) {
        emit disconnected({api::Error::Code::disconnected, message});
    }
}

void Client::drop_stream() {
    if (stream_ != nullptr) {
        stream_->disconnect(this);
        stream_->socket().disconnect(this);
        stream_->close();
        stream_->deleteLater(); // this may run inside one of its signals
        stream_ = nullptr;
    }
    const auto pending = std::exchange(pending_, {});
    for (const Pending& request : pending) {
        if (request.context) {
            request.reply(api::Error{api::Error::Code::disconnected,
                                     tr("The connection to the background service was lost.")});
        }
    }
}

Client::RequestId Client::send(const QString& method, const QJsonObject& params, QObject* context,
                               Reply<QJsonObject> reply) {
    const RequestId id = ++last_id_;
    pending_.insert(id, {context, std::move(reply)});
    stream_->send({{"id", id}, {"method", method}, {"params", params}});
    return id;
}

Client::RequestId Client::call(const QString& method, const QJsonObject& params, QObject* context,
                               Reply<QJsonObject> reply) {
    if (phase_ == Phase::connected) {
        return send(method, params, context, std::move(reply));
    }
    QTimer::singleShot(0, context, [reply = std::move(reply)] {
        reply(api::Error{api::Error::Code::disconnected,
                         tr("There is no connection to the background service.")});
    });
    return ++last_id_;
}

void Client::cancel(RequestId id) {
    const auto found = pending_.find(id);
    if (found == pending_.end() || phase_ != Phase::connected) {
        return;
    }
    const Pending pending = *found;
    pending_.erase(found);
    stream_->send({{"id", ++last_id_}, {"method", "cancel"}, {"params", QJsonObject{{"id", id}}}});
    if (pending.context) {
        QTimer::singleShot(0, pending.context, [reply = pending.reply] {
            reply(api::Error{api::Error::Code::cancelled, tr("Cancelled.")});
        });
    }
}

template <class T, class Read>
Client::RequestId Client::call_for(const QString& method, const QJsonObject& params,
                                   QObject* context, Reply<T> reply, Read read) {
    return call(method, params, context,
                [reply = std::move(reply), read](const api::Result<QJsonObject>& result) {
                    reply(convert<T>(result, read));
                });
}

Client::RequestId Client::call_for_done(const QString& method, const QJsonObject& params,
                                        QObject* context, Reply<api::Done> reply) {
    return call_for<api::Done>(method, params, context, std::move(reply),
                               [](const QJsonObject&) { return api::Done{}; });
}

Client::RequestId Client::subscribe() {
    return call("subscribe", {}, this, [this](const api::Result<QJsonObject>& result) {
        if (result) {
            QList<api::Torrent> torrents;
            api::read(*result, "torrents", torrents); // received() handles a failure
            emit torrents_reset(torrents);
        }
    });
}

Client::RequestId Client::list(QObject* context, Reply<QList<api::Torrent>> reply) {
    return call_for<QList<api::Torrent>>("list", {}, context, std::move(reply),
                                         [](const QJsonObject& result) {
                                             QList<api::Torrent> torrents;
                                             api::read(result, "torrents", torrents);
                                             return torrents;
                                         });
}

Client::RequestId Client::preview(const QString& source, const QStringList& peers, QObject* context,
                                  Reply<api::Preview> reply) {
    return call_for<api::Preview>(
        "preview", {{"source", source}, {"peers", QJsonArray::fromStringList(peers)}}, context,
        std::move(reply),
        [](const QJsonObject& result) { return api::parse<api::Preview>(result); });
}

Client::RequestId Client::add(const api::AddRequest& request, QObject* context,
                              Reply<api::Torrent> reply) {
    return call_for<api::Torrent>(
        "add", api::to_json(request), context, std::move(reply),
        [](const QJsonObject& result) { return api::parse<api::Torrent>(result); });
}

Client::RequestId Client::pause(const QStringList& ids, QObject* context, Reply<api::Done> reply) {
    return call_for_done("pause", with_ids(ids), context, std::move(reply));
}

Client::RequestId Client::resume(const QStringList& ids, QObject* context, Reply<api::Done> reply) {
    return call_for_done("resume", with_ids(ids), context, std::move(reply));
}

Client::RequestId Client::remove(const QStringList& ids, bool delete_files, QObject* context,
                                 Reply<api::Done> reply) {
    QJsonObject params = with_ids(ids);
    params.insert("delete_files", delete_files);
    return call_for_done("remove", params, context, std::move(reply));
}

Client::RequestId Client::recheck(const QStringList& ids, QObject* context,
                                  Reply<api::Done> reply) {
    return call_for_done("recheck", with_ids(ids), context, std::move(reply));
}

Client::RequestId Client::files(const QString& id, QObject* context,
                                Reply<QList<api::File>> reply) {
    return call_for<QList<api::File>>("files", {{"id", id}}, context, std::move(reply),
                                      [](const QJsonObject& result) {
                                          QList<api::File> files;
                                          api::read(result, "files", files);
                                          return files;
                                      });
}

Client::RequestId Client::set_wanted_files(const QString& id, const QList<int>& indexes,
                                           QObject* context, Reply<api::Done> reply) {
    QJsonArray wanted;
    for (const int index : indexes) {
        wanted.append(index);
    }
    return call_for_done("set_wanted_files", {{"id", id}, {"wanted_files", wanted}}, context,
                         std::move(reply));
}

Client::RequestId Client::peers(const QString& id, QObject* context,
                                Reply<QList<api::Peer>> reply) {
    return call_for<QList<api::Peer>>("peers", {{"id", id}}, context, std::move(reply),
                                      [](const QJsonObject& result) {
                                          QList<api::Peer> peers;
                                          api::read(result, "peers", peers);
                                          return peers;
                                      });
}

Client::RequestId Client::settings(QObject* context, Reply<api::Settings> reply) {
    return call_for<api::Settings>(
        "settings", {}, context, std::move(reply),
        [](const QJsonObject& result) { return api::parse<api::Settings>(result); });
}

Client::RequestId Client::set_settings(const api::Settings& settings, QObject* context,
                                       Reply<api::Settings> reply) {
    return call_for<api::Settings>(
        "set_settings", api::to_json(settings), context, std::move(reply),
        [](const QJsonObject& result) { return api::parse<api::Settings>(result); });
}

Client::RequestId Client::move_in_queue(const QString& id, int position, QObject* context,
                                        Reply<api::Done> reply) {
    return call_for_done("move_in_queue", {{"id", id}, {"position", position}}, context,
                         std::move(reply));
}

Client::RequestId Client::torrent_limits(const QString& id, QObject* context,
                                         Reply<api::TorrentLimits> reply) {
    return call_for<api::TorrentLimits>(
        "torrent_limits", {{"id", id}}, context, std::move(reply),
        [](const QJsonObject& result) { return api::parse<api::TorrentLimits>(result); });
}

Client::RequestId Client::set_torrent_limits(const QString& id, const api::TorrentLimits& limits,
                                             QObject* context, Reply<api::TorrentLimits> reply) {
    QJsonObject params = api::to_json(limits);
    params.insert("id", id);
    return call_for<api::TorrentLimits>(
        "set_torrent_limits", params, context, std::move(reply),
        [](const QJsonObject& result) { return api::parse<api::TorrentLimits>(result); });
}

Client::RequestId Client::rules_status(QObject* context, Reply<api::RulesStatus> reply) {
    return call_for<api::RulesStatus>(
        "rules_status", {}, context, std::move(reply),
        [](const QJsonObject& result) { return api::parse<api::RulesStatus>(result); });
}

Client::RequestId Client::shut_down(QObject* context, Reply<api::Done> reply) {
    return call_for_done("shutdown", {}, context, std::move(reply));
}

} // namespace torrent
