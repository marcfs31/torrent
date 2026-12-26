#pragma once

#include "protocol/types.h"

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

namespace torrent::gui {

// Names and paths in these come from strangers. Pass them through display_text() before showing
// them.
using api::AddRequest;
using api::File;
using api::Peer;
using api::Preview;
using api::RulesStatus;
using api::ScheduleEntry;
using api::SeedingLimits;
using api::Settings;
using api::State;
using api::Torrent;
using api::TorrentLimits;

// Everything the window needs from the program that does the downloading.
// Calls return at once, and the answers arrive as signals.
class Backend : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    // Connects, and answers with connection_changed(). Call it again to retry.
    virtual void start() = 0;

    [[nodiscard]] virtual bool is_connected() const = 0;
    [[nodiscard]] virtual Settings settings() const = 0;
    virtual void save_settings(const Settings& settings) = 0;

    // Saves everything and stops the downloads. Answers with stopped(), also when there is no
    // connection.
    virtual void shut_down() = 0;

    // Looks inside a magnet link, web link or .torrent file. Answers with previewed() or
    // preview_failed(), which carry the returned number. A magnet link can take minutes, or never
    // answer.
    virtual int preview(const QString& source) = 0;
    virtual void cancel_preview(int request) = 0;

    virtual void add(const AddRequest& request) = 0;
    virtual void pause(const QStringList& ids) = 0;
    virtual void resume(const QStringList& ids) = 0;
    virtual void remove(const QStringList& ids, bool delete_files) = 0;
    // Files are named by File::index. Every other file is skipped.
    virtual void set_wanted(const QString& id, const QList<int>& files) = 0;

    // Moves a download to this place, where 0 is the first.
    virtual void move_in_queue(const QString& id, int position) = 0;
    // Answers with limits_received().
    virtual void ask_limits(const QString& id) = 0;
    virtual void set_limits(const QString& id, const TorrentLimits& limits) = 0;
    [[nodiscard]] virtual RulesStatus rules_status() const = 0;

    // Chooses the torrent that files_changed() and peers_changed() report on. Empty for none.
    virtual void watch(const QString& id) = 0;

signals:
    // The problem is empty unless connecting failed or the connection was lost.
    void connection_changed(bool connected, const QString& problem);
    // Always the full list.
    void torrents_changed(const QList<torrent::api::Torrent>& torrents);
    void files_changed(const QString& id, const QList<torrent::api::File>& files);
    void peers_changed(const QString& id, const QList<torrent::api::Peer>& peers);
    void limits_received(const QString& id, const torrent::api::TorrentLimits& limits);
    void rules_status_changed(const torrent::api::RulesStatus& status);
    void previewed(int request, const torrent::api::Preview& preview);
    void preview_failed(int request, const QString& message);
    void stopped();
    // An action could not be done.
    void failed(const QString& message);
};

} // namespace torrent::gui
