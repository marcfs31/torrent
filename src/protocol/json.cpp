#include "protocol/json.h"

#include <array>
#include <limits>
#include <utility>

namespace torrent::api {

namespace {

constexpr std::array state_names{
    std::pair{State::fetching_details, "fetching_details"},
    std::pair{State::checking, "checking"},
    std::pair{State::queued, "queued"},
    std::pair{State::downloading, "downloading"},
    std::pair{State::seeding, "seeding"},
    std::pair{State::paused, "paused"},
    std::pair{State::failed, "failed"},
};

constexpr std::array code_names{
    std::pair{Error::Code::bad_request, "bad_request"},
    std::pair{Error::Code::not_found, "not_found"},
    std::pair{Error::Code::failed, "failed"},
    std::pair{Error::Code::cancelled, "cancelled"},
    std::pair{Error::Code::disconnected, "disconnected"},
};

template <class Names, class Value> QString name_of(const Names& names, Value value) {
    for (const auto& [known, name] : names) {
        if (known == value) {
            return QString::fromLatin1(name);
        }
    }
    return {};
}

template <class Names, class Value>
void read_name(const QJsonObject& json, const char* key, const Names& names, Value& value) {
    QString text;
    read(json, key, text);
    if (text.isNull()) {
        return;
    }
    for (const auto& [known, name] : names) {
        if (text == QLatin1String(name)) {
            value = known;
            return;
        }
    }
    throw JsonError(std::string("\"") + key + "\" has an unknown value.");
}

[[noreturn]] void wrong_type(const char* key, const char* expected) {
    throw JsonError(std::string("\"") + key + "\" has to be " + expected + ".");
}

// JSON numbers are exact up to this size.
constexpr qint64 largest_exact = (qint64{1} << 53) - 1;

qint64 whole_number(const QJsonValue& field, const char* key, qint64 lowest, qint64 highest) {
    const double number = field.toDouble(0.5);
    // Compared as a double first, because converting one that is out of range is undefined.
    if (!(number >= static_cast<double>(lowest) && number <= static_cast<double>(highest)) ||
        static_cast<double>(static_cast<qint64>(number)) != number) {
        wrong_type(key, "a whole number in range");
    }
    return field.toInteger();
}

} // namespace

QString to_text(State state) {
    return name_of(state_names, state);
}

QString to_text(Error::Code code) {
    return name_of(code_names, code);
}

void read(const QJsonObject& json, const char* key, bool& value) {
    const QJsonValue field = json.value(QLatin1String(key));
    if (field.isUndefined()) {
        return;
    }
    if (!field.isBool()) {
        wrong_type(key, "true or false");
    }
    value = field.toBool();
}

void read(const QJsonObject& json, const char* key, int& value) {
    const QJsonValue field = json.value(QLatin1String(key));
    if (!field.isUndefined()) {
        value = static_cast<int>(whole_number(field, key, std::numeric_limits<int>::min(),
                                              std::numeric_limits<int>::max()));
    }
}

void read(const QJsonObject& json, const char* key, qint64& value) {
    const QJsonValue field = json.value(QLatin1String(key));
    if (!field.isUndefined()) {
        value = whole_number(field, key, -largest_exact, largest_exact);
    }
}

void read(const QJsonObject& json, const char* key, double& value) {
    const QJsonValue field = json.value(QLatin1String(key));
    if (field.isUndefined()) {
        return;
    }
    if (!field.isDouble()) {
        wrong_type(key, "a number");
    }
    value = field.toDouble();
}

void read(const QJsonObject& json, const char* key, QString& value) {
    const QJsonValue field = json.value(QLatin1String(key));
    if (field.isUndefined()) {
        return;
    }
    if (!field.isString()) {
        wrong_type(key, "text");
    }
    value = field.toString();
}

void read(const QJsonObject& json, const char* key, QStringList& value) {
    const QJsonValue field = json.value(QLatin1String(key));
    if (field.isUndefined()) {
        return;
    }
    if (!field.isArray()) {
        wrong_type(key, "a list");
    }
    value.clear();
    const QJsonArray array = field.toArray();
    for (const QJsonValue& item : array) {
        if (!item.isString()) {
            wrong_type(key, "a list of text");
        }
        value.append(item.toString());
    }
}

void read(const QJsonObject& json, const char* key, QList<int>& value) {
    const QJsonValue field = json.value(QLatin1String(key));
    if (field.isUndefined()) {
        return;
    }
    if (!field.isArray()) {
        wrong_type(key, "a list");
    }
    value.clear();
    const QJsonArray array = field.toArray();
    for (const QJsonValue& item : array) {
        value.append(static_cast<int>(whole_number(item, key, std::numeric_limits<int>::min(),
                                                   std::numeric_limits<int>::max())));
    }
}

QJsonObject to_json(const Torrent& value) {
    return {
        {"id", value.id},
        {"name", value.name},
        {"state", to_text(value.state)},
        {"error", value.error},
        {"folder", value.folder},
        {"finished", value.finished},
        {"progress", value.progress},
        {"done_bytes", value.done_bytes},
        {"total_bytes", value.total_bytes},
        {"uploaded_bytes", value.uploaded_bytes},
        {"ratio", value.ratio},
        {"download_rate", value.download_rate},
        {"upload_rate", value.upload_rate},
        {"peers", value.peers},
        {"added_at", value.added_at},
        {"seeding_seconds", value.seeding_seconds},
    };
}

void from_json(const QJsonObject& json, Torrent& value) {
    read(json, "id", value.id);
    read(json, "name", value.name);
    read_name(json, "state", state_names, value.state);
    read(json, "error", value.error);
    read(json, "folder", value.folder);
    read(json, "finished", value.finished);
    read(json, "progress", value.progress);
    read(json, "done_bytes", value.done_bytes);
    read(json, "total_bytes", value.total_bytes);
    read(json, "uploaded_bytes", value.uploaded_bytes);
    read(json, "ratio", value.ratio);
    read(json, "download_rate", value.download_rate);
    read(json, "upload_rate", value.upload_rate);
    read(json, "peers", value.peers);
    read(json, "added_at", value.added_at);
    read(json, "seeding_seconds", value.seeding_seconds);
}

QJsonObject to_json(const File& value) {
    return {
        {"index", value.index},           {"path", value.path},     {"size", value.size},
        {"done_bytes", value.done_bytes}, {"wanted", value.wanted},
    };
}

void from_json(const QJsonObject& json, File& value) {
    read(json, "index", value.index);
    read(json, "path", value.path);
    read(json, "size", value.size);
    read(json, "done_bytes", value.done_bytes);
    read(json, "wanted", value.wanted);
}

QJsonObject to_json(const Peer& value) {
    return {
        {"address", value.address},         {"client", value.client},
        {"progress", value.progress},       {"download_rate", value.download_rate},
        {"upload_rate", value.upload_rate},
    };
}

void from_json(const QJsonObject& json, Peer& value) {
    read(json, "address", value.address);
    read(json, "client", value.client);
    read(json, "progress", value.progress);
    read(json, "download_rate", value.download_rate);
    read(json, "upload_rate", value.upload_rate);
}

QJsonObject to_json(const Preview& value) {
    return {
        {"id", value.id},
        {"name", value.name},
        {"total_bytes", value.total_bytes},
        {"files", list_to_json(value.files)},
        {"already_added", value.already_added},
    };
}

void from_json(const QJsonObject& json, Preview& value) {
    read(json, "id", value.id);
    read(json, "name", value.name);
    read(json, "total_bytes", value.total_bytes);
    read(json, "files", value.files);
    read(json, "already_added", value.already_added);
}

QJsonObject to_json(const AddRequest& value) {
    QJsonObject json{
        {"source", value.source},
        {"folder", value.folder},
        {"paused", value.paused},
        {"peers", QJsonArray::fromStringList(value.peers)},
    };
    if (value.wanted_files) {
        QJsonArray files;
        for (const int index : *value.wanted_files) {
            files.append(index);
        }
        json.insert("wanted_files", files);
    }
    return json;
}

void from_json(const QJsonObject& json, AddRequest& value) {
    read(json, "source", value.source);
    read(json, "folder", value.folder);
    read(json, "paused", value.paused);
    read(json, "peers", value.peers);
    if (json.contains("wanted_files")) {
        read(json, "wanted_files", value.wanted_files.emplace());
    }
}

QJsonObject to_json(const Settings& value) {
    return {
        {"download_folder", value.download_folder},
        {"download_limit", value.download_limit},
        {"upload_limit", value.upload_limit},
        {"listen_port", value.listen_port},
        {"discovery", value.discovery},
    };
}

void from_json(const QJsonObject& json, Settings& value) {
    read(json, "download_folder", value.download_folder);
    read(json, "download_limit", value.download_limit);
    read(json, "upload_limit", value.upload_limit);
    read(json, "listen_port", value.listen_port);
    read(json, "discovery", value.discovery);
}

QJsonObject to_json(const ServiceInfo& value) {
    return {{"protocol", value.protocol}, {"version", value.version}, {"pid", value.pid}};
}

void from_json(const QJsonObject& json, ServiceInfo& value) {
    read(json, "protocol", value.protocol);
    read(json, "version", value.version);
    read(json, "pid", value.pid);
}

QJsonObject to_json(const Error& value) {
    return {{"code", to_text(value.code)}, {"message", value.message}};
}

void from_json(const QJsonObject& json, Error& value) {
    read_name(json, "code", code_names, value.code);
    read(json, "message", value.message);
}

} // namespace torrent::api
