#include "service/service.h"

#include "protocol/json.h"
#include "protocol/location.h"
#include "protocol/message_stream.h"

#include <QCoreApplication>
#include <QDir>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QStandardPaths>

#include <algorithm>
#include <chrono>
#include <utility>

using namespace std::chrono_literals;

namespace torrent {

namespace {

// A client that stops reading is dropped before its unread messages fill the memory.
constexpr qint64 most_unread = qint64{64} * 1024 * 1024;

class RequestError : public std::exception {
public:
    RequestError(api::Error::Code code, QString message) : error_{code, std::move(message)} {}
    [[nodiscard]] const api::Error& error() const { return error_; }

private:
    api::Error error_;
};

[[noreturn]] void bad_request(const QString& message) {
    throw RequestError(api::Error::Code::bad_request, message);
}

std::filesystem::path to_path(const QString& text) {
    return {text.toStdU16String()};
}

EngineOptions to_engine_options(const api::Settings& settings) {
    EngineOptions options;
    const std::string port = std::to_string(settings.listen_port);
    options.listen = "0.0.0.0:" + port + ",[::]:" + port;
    options.discovery = settings.discovery;
    options.download_limit = settings.download_limit;
    options.upload_limit = settings.upload_limit;
    return options;
}

api::State to_api(State state) {
    switch (state) {
    case State::fetching_metadata:
        return api::State::fetching_details;
    case State::checking:
        return api::State::checking;
    case State::queued:
        return api::State::queued;
    case State::downloading:
        return api::State::downloading;
    case State::finished:
        return api::State::seeding;
    case State::paused:
        return api::State::paused;
    case State::failed:
        break;
    }
    return api::State::failed;
}

api::Torrent to_api(const Engine::Id& id, const Status& status) {
    api::Torrent torrent;
    torrent.id = QString::fromStdString(id);
    torrent.name = QString::fromStdString(status.name);
    torrent.state = to_api(status.state);
    torrent.error = QString::fromStdString(status.error);
    torrent.folder = QDir::fromNativeSeparators(QString::fromStdString(status.folder));
    torrent.finished = status.finished;
    torrent.progress = status.progress;
    torrent.done_bytes = status.done_bytes;
    torrent.total_bytes = status.total_bytes;
    torrent.uploaded_bytes = status.uploaded_bytes;
    torrent.ratio = status.done_bytes > 0 ? static_cast<double>(status.uploaded_bytes) /
                                                static_cast<double>(status.done_bytes)
                                          : 0;
    torrent.download_rate = status.download_rate;
    torrent.upload_rate = status.upload_rate;
    torrent.peers = status.peers;
    torrent.added_at = status.added_at;
    torrent.seeding_seconds = status.seeding_seconds;
    return torrent;
}

QList<api::File> to_api(const std::vector<FileStatus>& from) {
    QList<api::File> files;
    for (const FileStatus& file : from) {
        files.append({file.index, QString::fromStdString(file.path), file.size, file.done_bytes,
                      file.wanted});
    }
    return files;
}

QJsonObject to_json(const Engine::Contents& contents, bool already_added) {
    api::Preview preview;
    preview.id = QString::fromStdString(contents.id);
    preview.name = QString::fromStdString(contents.name);
    preview.files = to_api(contents.files);
    for (const api::File& file : std::as_const(preview.files)) {
        preview.total_bytes += file.size;
    }
    preview.already_added = already_added;
    return api::to_json(preview);
}

std::vector<std::string> to_std(const QStringList& list) {
    std::vector<std::string> result;
    for (const QString& item : list) {
        result.push_back(item.toStdString());
    }
    return result;
}

// A client runs in another folder than the service, so only full paths make sense.
void check_source(const QString& source) {
    const bool is_link = source.startsWith("magnet:", Qt::CaseInsensitive) ||
                         source.startsWith("http://", Qt::CaseInsensitive) ||
                         source.startsWith("https://", Qt::CaseInsensitive);
    if (!is_link && !QDir::isAbsolutePath(source)) {
        bad_request("Send the full path of the .torrent file.");
    }
}

void check(const api::Settings& settings) {
    if (!QDir::isAbsolutePath(settings.download_folder)) {
        bad_request("The download folder has to be a full path.");
    }
    if (settings.download_limit < 0 || settings.upload_limit < 0) {
        bad_request("A speed limit cannot be negative.");
    }
    if (settings.listen_port < 0 || settings.listen_port > 65535) {
        bad_request("The port has to be between 0 and 65535.");
    }
}

api::Settings load_settings(const Database& database) {
    api::Settings settings;
    settings.download_folder = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    const std::string stored = database.setting("general");
    try {
        api::Settings loaded = settings;
        api::from_json(QJsonDocument::fromJson(QByteArray::fromStdString(stored)).object(), loaded);
        check(loaded);
        return loaded;
    } catch (const std::exception&) {
        qWarning("The stored settings are damaged, so the defaults are used.");
        return settings;
    }
}

} // namespace

Service::Service(const QString& data_folder, QObject* parent)
    : QObject(parent), data_folder_(data_folder),
      database_((data_folder + "/torrents.db").toStdString()), settings_(load_settings(database_)),
      engine_(to_engine_options(settings_)) {
    add_handlers();
    for (const auto& [id, data] : database_.torrents()) {
        try {
            engine_.load(id, data);
        } catch (const EngineError& error) {
            qWarning("Skipped torrent %s. %s", id.c_str(), error.what());
        }
    }
    server_.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&server_, &QLocalServer::newConnection, this, &Service::accept);

    // From libtorrent's thread to this one.
    engine_.set_notify(
        [this] { QMetaObject::invokeMethod(this, &Service::handle_events, Qt::QueuedConnection); });
    connect(&refresh_timer_, &QTimer::timeout, this, [this] { engine_.refresh(); });
    refresh_timer_.setInterval(1s);
    connect(&save_timer_, &QTimer::timeout, this, [this] { engine_.save_changed(); });
    save_timer_.start(60s);
    stop_timer_.setSingleShot(true);
    connect(&stop_timer_, &QTimer::timeout, this, [this] {
        qWarning("Some torrents took too long to save.");
        finish_stopping();
    });
}

Service::~Service() {
    const auto clients = clients_.keys();
    for (MessageStream* const client : clients) {
        client->disconnect(this);
        client->socket().disconnect(this);
    }
}

bool Service::listen() {
    const QString name = socket_name(data_folder_);
    // The caller holds the lock on the data folder, so a socket that is still there is a leftover.
    QLocalServer::removeServer(name);
    if (!server_.listen(name)) {
        qWarning("Could not listen for clients: %s", qPrintable(server_.errorString()));
        return false;
    }
    return true;
}

void Service::accept() {
    while (QLocalSocket* const socket = server_.nextPendingConnection()) {
        auto* const client = new MessageStream(socket, this);
        clients_.insert(client, {});
        connect(client, &MessageStream::received, this,
                [this, client](const QJsonObject& message) { received(client, message); });
        connect(client, &MessageStream::broken, this, [this, client] { dropped(client); });
        connect(socket, &QLocalSocket::disconnected, this, [this, client] { dropped(client); });
    }
}

void Service::dropped(MessageStream* client) {
    if (clients_.remove(client) == 0) {
        return;
    }
    drop_previews([client](const Request& request) { return request.client == client; });
    client->close();
    client->deleteLater();
    if (std::none_of(clients_.cbegin(), clients_.cend(),
                     [](const Client& other) { return other.subscribed; })) {
        refresh_timer_.stop();
    }
}

void Service::answer(const Request& request, const QJsonObject& result) {
    if (request.client) {
        request.client->send({{"id", request.id}, {"result", result}});
    }
}

void Service::refuse(const Request& request, const api::Error& error) {
    if (request.client) {
        request.client->send({{"id", request.id}, {"error", api::to_json(error)}});
    }
}

void Service::send_event(const QString& event, const QJsonObject& data) {
    const auto clients = clients_.keys();
    for (MessageStream* const client : clients) {
        if (!clients_.value(client).subscribed) {
            continue;
        }
        if (client->socket().bytesToWrite() > most_unread) {
            qWarning("Dropped a client that does not read its messages.");
            dropped(client);
            continue;
        }
        client->send({{"event", event}, {"data", data}});
    }
}

void Service::received(MessageStream* stream, const QJsonObject& message) {
    if (!clients_.contains(stream)) {
        return;
    }
    Request request{stream, 0};
    api::Error error;
    try {
        QString method;
        api::read(message, "id", request.id);
        api::read(message, "method", method);
        const Client client = clients_.value(stream);
        const auto handler = handlers_.constFind(method);
        if (handler == handlers_.cend()) {
            bad_request("There is no request called \"" + method + "\".");
        }
        if (!client.greeted && method != "hello") {
            bad_request("The first request has to be \"hello\".");
        }
        if (!client.matches && method != "hello" && method != "shutdown") {
            bad_request("This program and the background service are of different versions.");
        }
        if (stopping_ && method != "hello" && method != "shutdown") {
            throw RequestError(api::Error::Code::failed, "The background service is stopping.");
        }
        (*handler)(request, message.value("params").toObject());
        return;
    } catch (const RequestError& failure) {
        error = failure.error();
    } catch (const api::JsonError& failure) {
        error = {api::Error::Code::bad_request, QString::fromUtf8(failure.what())};
    } catch (const std::exception& failure) {
        error = {api::Error::Code::failed, QString::fromUtf8(failure.what())};
    }
    refuse(request, error);
}

void Service::add_handlers() {
    const auto change_each = [this](void (Engine::*change)(const Engine::Id&)) {
        return [this, change](const Request& request, const QJsonObject& params) {
            const QStringList ids = read_ids(params);
            for (const QString& id : ids) {
                (engine_.*change)(id.toStdString());
            }
            engine_.refresh();
            answer(request, {});
        };
    };
    handlers_ = {
        {"hello", [this](const auto& request, const auto& params) { hello(request, params); }},
        {"subscribe",
         [this](const Request& request, const QJsonObject&) {
             // The others hear the news first, so that everyone starts from the same state.
             publish(engine_.statuses());
             clients_[request.client].subscribed = true;
             refresh_timer_.start();
             answer(request, {{"torrents", api::list_to_json(published_.values())}});
         }},
        {"list",
         [this](const Request& request, const QJsonObject&) {
             QJsonArray torrents;
             for (const auto& [id, status] : engine_.statuses()) {
                 torrents.append(api::to_json(to_api(id, status)));
             }
             answer(request, {{"torrents", torrents}});
         }},
        {"preview", [this](const auto& request, const auto& params) { preview(request, params); }},
        {"add", [this](const auto& request, const auto& params) { add(request, params); }},
        {"pause", change_each(&Engine::pause)},
        {"resume", change_each(&Engine::resume)},
        {"recheck", change_each(&Engine::recheck)},
        {"remove", [this](const auto& request, const auto& params) { remove(request, params); }},
        {"files",
         [this](const Request& request, const QJsonObject& params) {
             answer(request,
                    {{"files", api::list_to_json(to_api(engine_.files(read_id(params))))}});
         }},
        {"set_wanted_files",
         [this](const Request& request, const QJsonObject& params) {
             QList<int> wanted;
             api::read(params, "wanted_files", wanted);
             engine_.set_wanted_files(read_id(params), {wanted.cbegin(), wanted.cend()});
             engine_.refresh();
             answer(request, {});
         }},
        {"peers",
         [this](const Request& request, const QJsonObject& params) {
             QList<api::Peer> peers;
             for (const PeerStatus& peer : engine_.peers(read_id(params))) {
                 peers.append({QString::fromStdString(peer.address),
                               QString::fromStdString(peer.client), peer.progress,
                               peer.download_rate, peer.upload_rate});
             }
             answer(request, {{"peers", api::list_to_json(peers)}});
         }},
        {"settings", [this](const Request& request,
                            const QJsonObject&) { answer(request, api::to_json(settings_)); }},
        {"set_settings",
         [this](const auto& request, const auto& params) { set_settings(request, params); }},
        {"cancel", [this](const auto& request, const auto& params) { cancel(request, params); }},
        {"shutdown",
         [this](const Request& request, const QJsonObject&) {
             stop_requests_.append(request);
             stop();
         }},
    };
}

void Service::hello(const Request& request, const QJsonObject& params) {
    int protocol = 0;
    api::read(params, "protocol", protocol);
    Client& client = clients_[request.client];
    client.greeted = true;
    client.matches = protocol == api::protocol_version;
    api::ServiceInfo info;
    info.protocol = api::protocol_version;
    info.version = TORRENT_APP_VERSION;
    info.pid = QCoreApplication::applicationPid();
    answer(request, api::to_json(info));
}

void Service::preview(const Request& request, const QJsonObject& params) {
    QString source;
    QStringList peers;
    api::read(params, "source", source);
    api::read(params, "peers", peers);
    check_source(source);
    const Engine::Id id = engine_.open_preview(source.toStdString(), to_std(peers));
    if (const auto contents = engine_.preview_contents(id)) {
        answer(request, to_json(*contents, engine_.contains(id)));
    } else {
        previews_.insert(QString::fromStdString(id), request);
    }
}

void Service::got_details(const QString& id) {
    const auto contents = engine_.preview_contents(id.toStdString());
    if (!contents) {
        return;
    }
    const QList<Request> requests = previews_.values(id);
    previews_.remove(id);
    for (const Request& request : requests) {
        answer(request, to_json(*contents, engine_.contains(contents->id)));
    }
}

void Service::drop_previews(const std::function<bool(const Request&)>& matches) {
    const QStringList ids = previews_.uniqueKeys();
    previews_.removeIf([&](const QMultiHash<QString, Request>::iterator& preview) {
        return matches(preview.value());
    });
    for (const QString& id : ids) {
        if (!previews_.contains(id)) {
            engine_.close_preview(id.toStdString());
        }
    }
}

void Service::add(const Request& request, const QJsonObject& params) {
    const auto wanted = api::parse<api::AddRequest>(params);
    check_source(wanted.source);
    const QString folder = wanted.folder.isEmpty() ? settings_.download_folder : wanted.folder;
    if (!QDir::isAbsolutePath(folder)) {
        bad_request("The folder has to be a full path.");
    }
    AddOptions options;
    options.folder = to_path(folder);
    options.peers = to_std(wanted.peers);
    options.paused = wanted.paused;
    if (wanted.wanted_files) {
        options.wanted_files.emplace(wanted.wanted_files->cbegin(), wanted.wanted_files->cend());
    }
    const Engine::Id id = engine_.add(wanted.source.toStdString(), options);
    handle_events(); // stores it before the client hears that it was added
    engine_.refresh();
    answer(request, api::to_json(to_api(id, engine_.status(id))));
}

void Service::remove(const Request& request, const QJsonObject& params) {
    bool delete_files = false;
    api::read(params, "delete_files", delete_files);
    const QStringList ids = read_ids(params);
    removals_.append({request, ids, {}});
    for (const QString& id : ids) {
        // Someone who waits for the details of this torrent would wait forever.
        const QList<Request> requests = previews_.values(id);
        previews_.remove(id);
        for (const Request& waiting : requests) {
            refuse(waiting, {api::Error::Code::cancelled, "The torrent was removed."});
        }
        engine_.remove(id.toStdString(), delete_files);
        database_.remove_torrent(id.toStdString());
        published_.remove(id);
    }
    send_event("torrents_removed", {{"ids", QJsonArray::fromStringList(ids)}});
    handle_events();
}

void Service::removed(const QString& id, const QString& problem) {
    for (Removal& removal : removals_) {
        if (removal.waiting.removeOne(id) && !problem.isEmpty()) {
            removal.problems.append(problem);
        }
    }
    for (const Removal& removal : std::as_const(removals_)) {
        if (!removal.waiting.isEmpty()) {
            continue;
        }
        if (removal.problems.isEmpty()) {
            answer(removal.request, {});
        } else {
            refuse(removal.request,
                   {api::Error::Code::failed,
                    "Removed from the list, but some files could not be deleted: " +
                        removal.problems.join(", ") + "."});
        }
    }
    removals_.removeIf([](const Removal& removal) { return removal.waiting.isEmpty(); });
}

void Service::set_settings(const Request& request, const QJsonObject& params) {
    api::Settings changed = settings_;
    api::from_json(params, changed);
    check(changed);
    if (changed != settings_) {
        database_.store_setting(
            "general",
            QJsonDocument(api::to_json(changed)).toJson(QJsonDocument::Compact).toStdString());
        settings_ = changed;
        engine_.set_options(to_engine_options(settings_));
        send_event("settings_changed", api::to_json(settings_));
    }
    answer(request, api::to_json(settings_));
}

void Service::cancel(const Request& request, const QJsonObject& params) {
    qint64 id = 0;
    api::read(params, "id", id);
    bool found = false;
    drop_previews([&](const Request& open) {
        const bool matches = open.client == request.client && open.id == id;
        found = found || matches;
        return matches;
    });
    // Other requests are too short to cancel, so they just finish.
    if (found) {
        refuse({request.client, id}, {api::Error::Code::cancelled, "Cancelled."});
    }
    answer(request, {});
}

QStringList Service::read_ids(const QJsonObject& params) const {
    QStringList ids;
    api::read(params, "ids", ids);
    if (ids.isEmpty()) {
        bad_request("The request names no torrents.");
    }
    ids.removeDuplicates();
    for (const QString& id : std::as_const(ids)) {
        if (!engine_.contains(id.toStdString())) {
            throw RequestError(api::Error::Code::not_found, "There is no such torrent.");
        }
    }
    return ids;
}

std::string Service::read_id(const QJsonObject& params) const {
    QString id;
    api::read(params, "id", id);
    if (!engine_.contains(id.toStdString())) {
        throw RequestError(api::Error::Code::not_found, "There is no such torrent.");
    }
    return id.toStdString();
}

void Service::handle_events() {
    const Engine::Events events = engine_.poll();
    for (const auto& [id, data] : events.to_store) {
        // It can be gone by the time libtorrent answers.
        if (!engine_.contains(id)) {
            continue;
        }
        try {
            database_.store_torrent(id, data);
        } catch (const DatabaseError& error) {
            qWarning("Could not store torrent %s. %s", id.c_str(), error.what());
        }
    }
    for (const Engine::Id& id : events.got_details) {
        got_details(QString::fromStdString(id));
    }
    for (const auto& [id, problem] : events.removed) {
        removed(QString::fromStdString(id), QString::fromStdString(problem));
    }
    publish(events.changed);
    if (stopping_ && !engine_.is_saving()) {
        finish_stopping();
    }
}

void Service::publish(const std::vector<std::pair<Engine::Id, Status>>& statuses) {
    QList<api::Torrent> changed;
    for (const auto& [id, status] : statuses) {
        if (!engine_.contains(id)) {
            continue;
        }
        const api::Torrent torrent = to_api(id, status);
        const auto known = published_.constFind(torrent.id);
        if (known == published_.cend() || *known != torrent) {
            published_.insert(torrent.id, torrent);
            changed.append(torrent);
        }
    }
    if (!changed.isEmpty()) {
        send_event("torrents_changed", {{"torrents", api::list_to_json(changed)}});
    }
}

void Service::stop() {
    if (stopping_) {
        return;
    }
    stopping_ = true;
    server_.close(); // a new service can take over the socket once this one is gone
    refresh_timer_.stop();
    save_timer_.stop();
    engine_.save_changed();
    stop_timer_.start(10s);
    QMetaObject::invokeMethod(this, &Service::handle_events, Qt::QueuedConnection);
}

void Service::finish_stopping() {
    if (std::exchange(stopped_, true)) {
        return;
    }
    stop_timer_.stop();
    for (const Request& request : std::exchange(stop_requests_, {})) {
        answer(request, {});
    }
    const auto clients = clients_.keys();
    for (MessageStream* const client : clients) {
        if (client->socket().bytesToWrite() > 0) {
            client->socket().waitForBytesWritten(1000);
        }
        dropped(client);
    }
    emit stopped();
}

} // namespace torrent
