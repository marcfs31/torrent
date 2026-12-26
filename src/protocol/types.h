#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <cstdint>
#include <optional>
#include <variant>

// What the background service and its clients send each other. docs/protocol.md describes the
// messages. Text that comes from a torrent is not safe to print in a terminal, see printable().
namespace torrent::api {

// Raised when a change would break a client or service of another version.
constexpr int protocol_version = 1;

enum class State {
    fetching_details, // a magnet link whose name and files are not known yet
    checking,
    queued,
    downloading,
    seeding,
    paused,
    failed,
};

struct Torrent {
    QString id; // the info hash in hex, which never changes
    QString name;
    State state = State::fetching_details;
    QString error; // why it failed, empty otherwise
    QString folder;
    bool finished = false; // every wanted file is complete, also while paused
    double progress = 0;   // 0 to 1, of the wanted files, or of the check while checking
    qint64 done_bytes = 0; // of the wanted files
    qint64 total_bytes = 0;
    qint64 uploaded_bytes = 0; // since it was added
    double ratio = 0;          // uploaded_bytes / done_bytes, or 0
    int download_rate = 0;     // bytes per second
    int upload_rate = 0;
    int peers = 0;
    qint64 added_at = 0; // seconds since 1970
    qint64 seeding_seconds = 0;

    bool operator==(const Torrent&) const = default;
};

struct File {
    int index = 0; // can skip numbers
    QString path;  // relative to the torrent's folder, with / between folders
    qint64 size = 0;
    qint64 done_bytes = 0;
    bool wanted = true;

    bool operator==(const File&) const = default;
};

struct Peer {
    QString address; // with the port
    QString client;
    double progress = 0;
    int download_rate = 0;
    int upload_rate = 0;

    bool operator==(const Peer&) const = default;
};

// What a source holds, before it is added.
struct Preview {
    QString id;
    QString name;
    qint64 total_bytes = 0;
    QList<File> files;
    bool already_added = false;

    bool operator==(const Preview&) const = default;
};

struct AddRequest {
    QString source;                         // magnet link, or full path of a .torrent file
    QString folder;                         // full path, or empty for the default folder
    std::optional<QList<int>> wanted_files; // File::index from a preview, or every file
    bool paused = false;
    QStringList peers; // extra peers to try, as address:port

    bool operator==(const AddRequest&) const = default;
};

struct Settings {
    QString download_folder;
    int download_limit = 0; // bytes per second, 0 for no limit
    int upload_limit = 0;
    int listen_port = 6881; // 0 picks a free one
    bool discovery = true;  // find peers with DHT, the local network and router port mapping

    bool operator==(const Settings&) const = default;
};

struct ServiceInfo {
    int protocol = 0;
    QString version;
    qint64 pid = 0;

    bool operator==(const ServiceInfo&) const = default;
};

struct Error {
    enum class Code {
        bad_request,  // the message or a value in it is not valid
        not_found,    // there is no such torrent
        failed,       // the service could not do it, and `message` says why
        cancelled,    // the client cancelled the request
        disconnected, // there is no connection to the service
    };
    Code code = Code::failed;
    QString message; // a full sentence to show the user
};

// A value, or why there is none.
template <class T> class Result {
public:
    Result(T value) : content_(std::move(value)) {}
    Result(Error error) : content_(std::move(error)) {}

    explicit operator bool() const { return content_.index() == 0; }
    const T& operator*() const { return std::get<0>(content_); }
    const T* operator->() const { return &std::get<0>(content_); }
    [[nodiscard]] const Error& error() const { return std::get<1>(content_); }

private:
    std::variant<T, Error> content_;
};

struct Done {}; // the result of requests that return nothing

} // namespace torrent::api
