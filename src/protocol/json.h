#pragma once

#include "protocol/types.h"

#include <QJsonArray>
#include <QJsonObject>

#include <stdexcept>

// Converts the types to and from JSON.
namespace torrent::api {

// A message has a value of the wrong kind. The text is safe to show.
class JsonError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

QString to_text(State state);
QString to_text(Error::Code code);

QJsonObject to_json(const Torrent& value);
QJsonObject to_json(const File& value);
QJsonObject to_json(const Peer& value);
QJsonObject to_json(const Preview& value);
QJsonObject to_json(const AddRequest& value);
QJsonObject to_json(const Settings& value);
QJsonObject to_json(const SeedingLimits& value);
QJsonObject to_json(const ScheduleEntry& value);
QJsonObject to_json(const TorrentLimits& value);
QJsonObject to_json(const RulesStatus& value);
QJsonObject to_json(const ServiceInfo& value);
QJsonObject to_json(const Error& value);

// Reads the fields that are present and leaves the others as they are in `value`. Fields that this
// version does not know are skipped. Throws JsonError if a field has the wrong type or range.
void from_json(const QJsonObject& json, Torrent& value);
void from_json(const QJsonObject& json, File& value);
void from_json(const QJsonObject& json, Peer& value);
void from_json(const QJsonObject& json, Preview& value);
void from_json(const QJsonObject& json, AddRequest& value);
void from_json(const QJsonObject& json, Settings& value);
void from_json(const QJsonObject& json, SeedingLimits& value);
void from_json(const QJsonObject& json, ScheduleEntry& value);
void from_json(const QJsonObject& json, TorrentLimits& value);
void from_json(const QJsonObject& json, RulesStatus& value);
void from_json(const QJsonObject& json, ServiceInfo& value);
void from_json(const QJsonObject& json, Error& value);

// Reads one field of an object into `value` if it is present. Throws JsonError.
void read(const QJsonObject& json, const char* key, bool& value);
void read(const QJsonObject& json, const char* key, int& value);
void read(const QJsonObject& json, const char* key, qint64& value);
void read(const QJsonObject& json, const char* key, double& value);
void read(const QJsonObject& json, const char* key, QString& value);
void read(const QJsonObject& json, const char* key, QStringList& value);
void read(const QJsonObject& json, const char* key, QList<int>& value);

template <class T> T parse(const QJsonObject& json) {
    T value;
    from_json(json, value);
    return value;
}

template <class T> QJsonArray list_to_json(const QList<T>& values) {
    QJsonArray array;
    for (const T& value : values) {
        array.append(to_json(value));
    }
    return array;
}

template <class T> void read(const QJsonObject& json, const char* key, QList<T>& value) {
    const QJsonValue field = json.value(QLatin1String(key));
    if (field.isUndefined()) {
        return;
    }
    if (!field.isArray()) {
        throw JsonError(std::string("\"") + key + "\" has to be a list.");
    }
    value.clear();
    const QJsonArray array = field.toArray();
    for (const QJsonValue item : array) {
        if (!item.isObject()) {
            throw JsonError(std::string("\"") + key + "\" has to hold objects.");
        }
        value.append(parse<T>(item.toObject()));
    }
}

} // namespace torrent::api
