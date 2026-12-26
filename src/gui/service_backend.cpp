#include "gui/service_backend.h"

namespace torrent::gui {

ServiceBackend::ServiceBackend(QObject* parent) : ServiceBackend(Client::Options{}, parent) {}

ServiceBackend::ServiceBackend(const Client::Options& options, QObject* parent)
    : Backend(parent), client_(options, nullptr) {
    details_timer_.setInterval(1000);
    connect(&details_timer_, &QTimer::timeout, this, &ServiceBackend::refresh_details);
    connect(&client_, &Client::connected, this, &ServiceBackend::connected);
    connect(&client_, &Client::disconnected, this,
            [this](const api::Error& reason) { lost(reason.message); });
    connect(&client_, &Client::torrents_reset, this, [this](const QList<Torrent>& torrents) {
        torrents_.clear();
        for (const Torrent& torrent : torrents) {
            torrents_.insert(torrent.id, torrent);
        }
        publish();
    });
    connect(&client_, &Client::torrents_changed, this, [this](const QList<Torrent>& torrents) {
        for (const Torrent& torrent : torrents) {
            torrents_.insert(torrent.id, torrent);
        }
        publish();
    });
    connect(&client_, &Client::torrents_removed, this, [this](const QStringList& ids) {
        for (const QString& id : ids) {
            torrents_.remove(id);
        }
        publish();
    });
    connect(&client_, &Client::settings_changed, this,
            [this](const Settings& settings) { settings_ = settings; });
    connect(&client_, &Client::rules_status_changed, this, &ServiceBackend::set_rules_status);
}

void ServiceBackend::start() {
    client_.open();
}

void ServiceBackend::connected() {
    // The add dialog needs the download folder, so the window waits for the settings.
    client_.settings(this, [this](const api::Result<Settings>& result) {
        if (!result) {
            if (result.error().code != api::Error::Code::disconnected) {
                client_.close();
                lost(result.error().message);
            }
            return;
        }
        settings_ = *result;
        ready_ = true;
        emit connection_changed(true, {});
        client_.subscribe();
        client_.rules_status(this, [this](const api::Result<RulesStatus>& status) {
            if (status) {
                set_rules_status(*status);
            }
        });
        details_timer_.start();
        refresh_details();
    });
}

void ServiceBackend::lost(const QString& problem) {
    ready_ = false;
    details_timer_.stop();
    previews_.clear();
    torrents_.clear();
    emit connection_changed(false, problem);
    publish();
    set_rules_status({});
}

void ServiceBackend::set_rules_status(const RulesStatus& status) {
    rules_status_ = status;
    emit rules_status_changed(status);
}

void ServiceBackend::publish() {
    emit torrents_changed(torrents_.values());
}

template <class T> Client::Reply<T> ServiceBackend::report_failure() {
    return [this](const api::Result<T>& result) {
        // The window already shows that the connection is gone.
        if (!result && result.error().code != api::Error::Code::disconnected) {
            emit failed(result.error().message);
        }
    };
}

void ServiceBackend::save_settings(const Settings& settings) {
    client_.set_settings(settings, this, [this](const api::Result<Settings>& result) {
        if (result) {
            settings_ = *result;
        }
        report_failure<Settings>()(result);
    });
}

void ServiceBackend::shut_down() {
    client_.shut_down(this, [this](const api::Result<api::Done>&) { emit stopped(); });
}

int ServiceBackend::preview(const QString& source) {
    const int request = next_preview_++;
    const auto id =
        client_.preview(source, {}, this, [this, request](const api::Result<Preview>& result) {
            previews_.remove(request);
            if (result) {
                emit previewed(request, *result);
            } else if (result.error().code != api::Error::Code::cancelled) {
                emit preview_failed(request, result.error().message);
            }
        });
    previews_.insert(request, id);
    return request;
}

void ServiceBackend::cancel_preview(int request) {
    const auto found = previews_.constFind(request);
    if (found != previews_.constEnd()) {
        client_.cancel(previews_.take(request));
    }
}

void ServiceBackend::add(const AddRequest& request) {
    client_.add(request, this, report_failure<Torrent>());
}

void ServiceBackend::pause(const QStringList& ids) {
    client_.pause(ids, this, report_failure<api::Done>());
}

void ServiceBackend::resume(const QStringList& ids) {
    client_.resume(ids, this, report_failure<api::Done>());
}

void ServiceBackend::remove(const QStringList& ids, bool delete_files) {
    client_.remove(ids, delete_files, this, report_failure<api::Done>());
}

void ServiceBackend::set_wanted(const QString& id, const QList<int>& files) {
    ++choices_;
    ++unsaved_choices_;
    client_.set_wanted_files(id, files, this, [this](const api::Result<api::Done>& result) {
        --unsaved_choices_;
        report_failure<api::Done>()(result);
        refresh_details();
    });
}

void ServiceBackend::move_in_queue(const QString& id, int position) {
    client_.move_in_queue(id, position, this, report_failure<api::Done>());
}

void ServiceBackend::ask_limits(const QString& id) {
    client_.torrent_limits(id, this, [this, id](const api::Result<TorrentLimits>& result) {
        if (result) {
            emit limits_received(id, *result);
        }
        report_failure<TorrentLimits>()(result);
    });
}

void ServiceBackend::set_limits(const QString& id, const TorrentLimits& limits) {
    client_.set_torrent_limits(id, limits, this, report_failure<TorrentLimits>());
}

void ServiceBackend::watch(const QString& id) {
    watched_ = id;
    refresh_details();
}

void ServiceBackend::refresh_details() {
    if (!ready_ || watched_.isEmpty()) {
        return;
    }
    const auto files_reply = [this, id = watched_,
                              choices = choices_](const api::Result<QList<File>>& result) {
        // An older list would undo a choice in the window that the person just made.
        if (result && id == watched_ && choices == choices_ && unsaved_choices_ == 0) {
            emit files_changed(id, *result);
        }
    };
    client_.files(watched_, this, files_reply);
    client_.peers(watched_, this, [this, id = watched_](const api::Result<QList<Peer>>& result) {
        if (result && id == watched_) {
            emit peers_changed(id, *result);
        }
    });
}

} // namespace torrent::gui
