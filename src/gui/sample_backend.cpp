#include "gui/sample_backend.h"

#include "gui/format.h"
#include "web/web_link.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QFileInfo>
#include <QStandardPaths>
#include <QUrl>
#include <QUrlQuery>

#include <algorithm>
#include <limits>

namespace torrent::gui {

namespace {

constexpr int mib = 1024 * 1024;

QList<File> numbered(QList<File> files) {
    for (int i = 0; i < files.size(); ++i) {
        files[i].index = i;
    }
    return files;
}

QList<File> sample_files() {
    return numbered({
        {.path = "Open Movies/Big Buck Bunny/big_buck_bunny_1080p.mp4", .size = 692LL * mib},
        {.path = "Open Movies/Big Buck Bunny/subtitles_en.srt", .size = 14'200},
        {.path = "Open Movies/Sintel/sintel_1080p.mkv", .size = 1180LL * mib},
        {.path = "Open Movies/Sintel/subtitles_en.srt", .size = 9'800},
        {.path = "Open Movies/Tears of Steel/tears_of_steel_1080p.mkv", .size = 557LL * mib},
        {.path = "Open Movies/README.txt", .size = 2'400},
    });
}

} // namespace

SampleBackend::SampleBackend(QObject* parent) : Backend(parent) {
    settings_.download_folder = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    timer_.setInterval(1000);
    connect(&timer_, &QTimer::timeout, this, [this] { advance(1); });

    insert("debian-13.2.0-amd64-netinst.iso", State::seeding, 1, 0,
           {{.path = "debian-13.2.0-amd64-netinst.iso", .size = 784LL * mib}});
    insert("Open Movies", State::downloading, 0.42, 9 * mib, sample_files());
    insert("ubuntu-24.04.3-desktop-amd64.iso", State::downloading, 0.873, 14 * mib,
           {{.path = "ubuntu-24.04.3-desktop-amd64.iso", .size = 6050LL * mib}});
    insert("LibreOffice 25.8 Windows", State::paused, 0.31, 3 * mib,
           {{.path = "LibreOffice_25.8_Win_x86-64.msi", .size = 355LL * mib}});
    insert("Project Gutenberg 2025 collection", State::failed, 0.67, 2 * mib,
           {{.path = "gutenberg-2025.zip", .size = 9800LL * mib}}, "The disk is full.");
    insert("Arch Linux 2026.12.01", State::queued, 0, 6 * mib,
           {{.path = "archlinux-2026.12.01-x86_64.iso", .size = 1400LL * mib}});
}

void SampleBackend::insert(const QString& name, State state, double progress, int rate,
                           const QList<File>& files, const QString& error) {
    Item item;
    item.files = files;
    item.rate = rate;
    for (File& file : item.files) {
        file.done_bytes = static_cast<qint64>(static_cast<double>(file.size) * progress);
    }
    item.torrent.id = QString::fromLatin1(
        QCryptographicHash::hash(QByteArray::number(next_id_), QCryptographicHash::Sha1).toHex());
    item.torrent.name = name;
    item.torrent.state = state;
    item.torrent.error = error;
    item.torrent.folder = settings_.download_folder;
    item.torrent.added_at = QDateTime::currentSecsSinceEpoch() - 3600LL * (12 - next_id_);
    for (int i = 0; i < 4; ++i) {
        // Addresses reserved for documentation.
        item.peers.append({.address = QStringLiteral("192.0.2.%1:6881").arg(next_id_ * 10 + i),
                           .client = i % 2 == 0 ? "qBittorrent 5.1" : "Transmission 4.1",
                           .progress = i == 3 ? 0.6 : 1.0});
    }
    ++next_id_;
    update_totals(item);
    item.torrent.uploaded_bytes = item.torrent.done_bytes / 3;
    items_.append(item);
}

void SampleBackend::start() {
    set_connected(true);
    timer_.start();
}

void SampleBackend::set_connected(bool connected) {
    connected_ = connected;
    emit connection_changed(connected, connected ? QString() : tr("The sample was stopped."));
    publish();
}

void SampleBackend::save_settings(const Settings& settings) {
    settings_ = settings;
}

int SampleBackend::preview(const QString& source) {
    const int request = next_preview_++;
    previews_.insert(request, source);
    // Links have to ask others first, so they take longer.
    QTimer::singleShot(is_magnet(source) || is_web_link(source) ? 1500 : 0, this, [this, request] {
        if (previews_.contains(request)) {
            answer_preview(request, previews_.take(request));
        }
    });
    return request;
}

void SampleBackend::answer_preview(int request, const QString& source) {
    if (is_magnet(source) || is_web_link(source) ||
        source.endsWith(".torrent", Qt::CaseInsensitive)) {
        Preview preview;
        preview.name = "Open Movies";
        preview.files = sample_files();
        emit previewed(request, preview);
    } else {
        emit preview_failed(request,
                            tr("This is not a magnet link, a web link or a .torrent file."));
    }
}

void SampleBackend::cancel_preview(int request) {
    previews_.remove(request);
}

void SampleBackend::add(const AddRequest& request) {
    QString name =
        QFileInfo(is_web_link(request.source) ? QUrl(request.source).path() : request.source)
            .completeBaseName();
    if (is_magnet(request.source)) {
        name = QUrlQuery(QUrl(request.source)).queryItemValue("dn", QUrl::FullyDecoded);
    }
    QList<File> files = sample_files();
    if (request.wanted_files) {
        for (int i = 0; i < files.size(); ++i) {
            files[i].wanted = request.wanted_files->contains(i);
        }
    }
    insert(name.isEmpty() ? tr("Unnamed torrent") : name,
           request.paused ? State::paused : State::downloading, 0, 5 * mib, files);
    items_.last().torrent.folder = request.folder;
    items_.last().torrent.added_at = QDateTime::currentSecsSinceEpoch();
    publish();
}

void SampleBackend::pause(const QStringList& ids) {
    for (Item& item : items_) {
        if (ids.contains(item.torrent.id)) {
            item.torrent.state = State::paused;
        }
    }
    advance(0);
}

void SampleBackend::resume(const QStringList& ids) {
    for (Item& item : items_) {
        if (ids.contains(item.torrent.id)) {
            item.torrent.error.clear();
            item.torrent.state = item.torrent.progress >= 1 ? State::seeding : State::downloading;
        }
    }
    advance(0);
}

void SampleBackend::remove(const QStringList& ids, bool) {
    items_.removeIf([&](const Item& item) { return ids.contains(item.torrent.id); });
    publish();
}

void SampleBackend::set_wanted(const QString& id, const QList<int>& files) {
    if (Item* const item = find(id)) {
        for (File& file : item->files) {
            file.wanted = files.contains(file.index);
        }
        update_totals(*item);
        publish();
    }
}

void SampleBackend::move_in_queue(const QString& id, int position) {
    QStringList queue;
    for (const Item& item : items_) {
        if (item.torrent.queue_position >= 0) {
            queue.append(item.torrent.id);
        }
    }
    std::sort(queue.begin(), queue.end(), [this](const QString& a, const QString& b) {
        return find(a)->torrent.queue_position < find(b)->torrent.queue_position;
    });
    if (queue.removeOne(id)) {
        queue.insert(std::clamp<qsizetype>(position, 0, queue.size()), id);
    }
    for (int place = 0; place < queue.size(); ++place) {
        find(queue[place])->torrent.queue_position = place;
    }
    publish();
}

void SampleBackend::ask_limits(const QString& id) {
    if (const Item* const item = find(id)) {
        emit limits_received(id, item->limits);
    }
}

void SampleBackend::set_limits(const QString& id, const TorrentLimits& limits) {
    if (Item* const item = find(id)) {
        item->limits = limits;
    }
}

void SampleBackend::set_rules_status(const RulesStatus& status) {
    rules_status_ = status;
    emit rules_status_changed(status);
}

void SampleBackend::watch(const QString& id) {
    watched_ = id;
    publish();
}

void SampleBackend::advance(int seconds) {
    for (Item& item : items_) {
        Torrent& torrent = item.torrent;
        const bool running = torrent.state == State::downloading;
        qint64 budget = running ? static_cast<qint64>(item.rate) * seconds : 0;
        for (File& file : item.files) {
            const qint64 step = file.wanted ? std::min(budget, file.size - file.done_bytes) : 0;
            file.done_bytes += step;
            budget -= step;
        }
        update_totals(item);
        if (running && torrent.finished) {
            torrent.state = State::seeding;
        }
        const bool downloads = torrent.state == State::downloading;
        const bool uploads = downloads || torrent.state == State::seeding;
        torrent.download_rate = downloads ? item.rate : 0;
        torrent.upload_rate = uploads ? 700 * 1024 : 0;
        torrent.uploaded_bytes += static_cast<qint64>(torrent.upload_rate) * seconds;
        torrent.ratio = torrent.done_bytes > 0 ? static_cast<double>(torrent.uploaded_bytes) /
                                                     static_cast<double>(torrent.done_bytes)
                                               : 0;
        torrent.peers = uploads ? static_cast<int>(item.peers.size()) : 0;
        for (Peer& peer : item.peers) {
            peer.download_rate = torrent.download_rate / static_cast<int>(item.peers.size());
            peer.upload_rate = torrent.upload_rate / static_cast<int>(item.peers.size());
        }
    }
    publish();
}

void SampleBackend::update_totals(Item& item) {
    Torrent& torrent = item.torrent;
    torrent.done_bytes = 0;
    torrent.total_bytes = 0;
    for (const File& file : item.files) {
        if (file.wanted) {
            torrent.done_bytes += file.done_bytes;
            torrent.total_bytes += file.size;
        }
    }
    torrent.finished = torrent.total_bytes > 0 && torrent.done_bytes == torrent.total_bytes;
    torrent.progress = torrent.total_bytes > 0 ? static_cast<double>(torrent.done_bytes) /
                                                     static_cast<double>(torrent.total_bytes)
                                               : 0;
}

SampleBackend::Item* SampleBackend::find(const QString& id) {
    const auto found = std::find_if(items_.begin(), items_.end(),
                                    [&](const Item& item) { return item.torrent.id == id; });
    return found == items_.end() ? nullptr : &*found;
}

QList<Torrent> SampleBackend::torrents() const {
    QList<Torrent> result;
    for (const Item& item : items_) {
        result.append(item.torrent);
    }
    return result;
}

QList<File> SampleBackend::files(const QString& id) const {
    for (const Item& item : items_) {
        if (item.torrent.id == id) {
            return item.files;
        }
    }
    return {};
}

void SampleBackend::update_queue() {
    // Closes the gaps, and puts new downloads at the end.
    QList<Item*> queue;
    for (Item& item : items_) {
        if (item.torrent.finished) {
            item.torrent.queue_position = -1;
        } else {
            queue.append(&item);
        }
    }
    std::stable_sort(queue.begin(), queue.end(), [](const Item* a, const Item* b) {
        const auto place = [](const Item* item) {
            const int position = item->torrent.queue_position;
            return position < 0 ? std::numeric_limits<int>::max() : position;
        };
        return place(a) < place(b);
    });
    for (int place = 0; place < queue.size(); ++place) {
        queue[place]->torrent.queue_position = place;
    }
}

void SampleBackend::publish() {
    update_queue();
    if (!connected_) {
        emit torrents_changed({});
        return;
    }
    emit torrents_changed(torrents());
    if (const Item* const item = find(watched_)) {
        emit files_changed(watched_, item->files);
        emit peers_changed(watched_, item->torrent.peers > 0 ? item->peers : QList<Peer>());
    }
}

} // namespace torrent::gui
