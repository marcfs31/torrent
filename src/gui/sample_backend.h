#pragma once

#include "gui/backend.h"

#include <QHash>
#include <QTimer>

namespace torrent::gui {

// Made-up torrents that seem to download, for the tests and for --demo. Uses no network and
// writes no files.
class SampleBackend : public Backend {
    Q_OBJECT

public:
    explicit SampleBackend(QObject* parent = nullptr);

    void start() override;
    [[nodiscard]] bool is_connected() const override { return connected_; }
    [[nodiscard]] Settings settings() const override { return settings_; }
    void save_settings(const Settings& settings) override;
    void shut_down() override { emit stopped(); }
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

    // Moves the sample downloads forward by this many seconds.
    void advance(int seconds);
    void set_connected(bool connected);
    void set_rules_status(const RulesStatus& status);

    [[nodiscard]] QList<Torrent> torrents() const;
    [[nodiscard]] QList<File> files(const QString& id) const;

private:
    struct Item {
        Torrent torrent;
        QList<File> files;
        QList<Peer> peers;
        int rate = 0; // download rate while it runs
        TorrentLimits limits;
    };

    void insert(const QString& name, State state, double progress, int rate,
                const QList<File>& files, const QString& error = {});
    void answer_preview(int request, const QString& source);
    void update_totals(Item& item);
    void update_queue();
    void publish();
    Item* find(const QString& id);

    QList<Item> items_;
    QHash<int, QString> previews_;
    Settings settings_;
    RulesStatus rules_status_;
    QTimer timer_;
    QString watched_;
    int next_preview_ = 1;
    int next_id_ = 1;
    bool connected_ = false;
};

} // namespace torrent::gui
