#pragma once

#include "client/client.h"
#include "gui/backend.h"

#include <QMap>
#include <QTimer>

namespace torrent::gui {

// Connects the window to the background service.
class ServiceBackend : public Backend {
    Q_OBJECT

public:
    explicit ServiceBackend(QObject* parent = nullptr);
    ServiceBackend(const Client::Options& options, QObject* parent);

    void start() override;
    [[nodiscard]] bool is_connected() const override { return ready_; }
    [[nodiscard]] Settings settings() const override { return settings_; }
    void save_settings(const Settings& settings) override;
    void shut_down() override;
    int preview(const QString& source) override;
    void cancel_preview(int request) override;
    void add(const AddRequest& request) override;
    void pause(const QStringList& ids) override;
    void resume(const QStringList& ids) override;
    void remove(const QStringList& ids, bool delete_files) override;
    void set_wanted(const QString& id, const QList<int>& files) override;
    void move_in_queue(const QString& id, int position) override;
    void ask_limits(const QString& id) override;
    void set_limits(const QString& id, const TorrentLimits& limits) override;
    [[nodiscard]] RulesStatus rules_status() const override { return rules_status_; }
    void watch(const QString& id) override;

private:
    void connected();
    void lost(const QString& problem);
    void refresh_details();
    void set_rules_status(const RulesStatus& status);
    void publish();
    template <class T> Client::Reply<T> report_failure();

    Client client_;
    bool ready_ = false; // connected, and the settings are known
    Settings settings_;
    RulesStatus rules_status_;
    QMap<QString, Torrent> torrents_;
    QHash<int, Client::RequestId> previews_;
    int next_preview_ = 1;
    QString watched_;
    QTimer details_timer_;
    // Counts file choices, to skip file lists that were asked for before the latest one.
    int choices_ = 0;
    int unsaved_choices_ = 0;
};

} // namespace torrent::gui
