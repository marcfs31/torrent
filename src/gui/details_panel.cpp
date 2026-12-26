#include "gui/details_panel.h"

#include "gui/file_tree.h"
#include "gui/format.h"
#include "gui/language.h"
#include "gui/problem_text.h"

#include <QDir>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QScrollArea>
#include <QTableWidget>

namespace torrent::gui {

DetailsPanel::DetailsPanel(QWidget* parent)
    : QTabWidget(parent), name_(new QLabel), files_(new FileTree(FileTree::Mode::follow)),
      peers_(new QTableWidget(0, 5)) {
    setDocumentMode(true);

    auto* const page = new QWidget;
    auto* const grid = new QGridLayout(page);
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(3, 1);
    grid->setHorizontalSpacing(12);
    // Names come from strangers, so no label here may read its text as HTML.
    name_->setObjectName("detailName");
    name_->setTextFormat(Qt::PlainText);
    name_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    name_->setWordWrap(true);
    QFont bold = name_->font();
    bold.setBold(true);
    name_->setFont(bold);
    grid->addWidget(name_, 0, 0, 1, 4);
    state_ = add_field(*grid, 1, 0, QT_TR_NOOP("Status:"));
    time_left_ = add_field(*grid, 1, 2, QT_TR_NOOP("Time left:"));
    downloaded_ = add_field(*grid, 2, 0, QT_TR_NOOP("Downloaded:"));
    uploaded_ = add_field(*grid, 2, 2, QT_TR_NOOP("Uploaded:"));
    ratio_ = add_field(*grid, 3, 0, QT_TR_NOOP("Ratio:"));
    added_ = add_field(*grid, 3, 2, QT_TR_NOOP("Added:"));
    folder_ = add_field(*grid, 4, 0, QT_TR_NOOP("Folder:"));
    hash_ = add_field(*grid, 4, 2, QT_TR_NOOP("Info hash:"));
    error_ = add_field(*grid, 5, 0, QT_TR_NOOP("Problem:"));
    error_label_ = qobject_cast<QLabel*>(grid->itemAtPosition(5, 0)->widget());
    grid->setRowStretch(6, 1);
    auto* const scroll = new QScrollArea;
    scroll->setWidget(page);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    addTab(scroll, QString());

    files_->setFrameShape(QFrame::NoFrame);
    addTab(files_, QString());

    peers_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    peers_->horizontalHeader()->resizeSection(0, 220);
    peers_->verticalHeader()->hide();
    peers_->verticalHeader()->setDefaultSectionSize(peers_->fontMetrics().height() + 8);
    peers_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    peers_->setSelectionBehavior(QAbstractItemView::SelectRows);
    peers_->setShowGrid(false);
    peers_->setFrameShape(QFrame::NoFrame);
    addTab(peers_, QString());
    keep_translated(*this, [this] {
        setTabText(0, tr("General"));
        setTabText(1, tr("Files"));
        setTabText(2, tr("Peers"));
        peers_->setHorizontalHeaderLabels(
            {tr("Address"), tr("Program"), tr("Has"), tr("Download"), tr("Upload")});
    });

    connect(files_, &FileTree::wanted_changed, this,
            [this](const QList<int>& files) { emit wanted_changed(id_, files); });
    set_torrent(nullptr);
}

QLabel* DetailsPanel::add_field(QGridLayout& grid, int row, int column, const char* label) {
    auto* const value = new QLabel;
    value->setTextFormat(Qt::PlainText);
    value->setTextInteractionFlags(Qt::TextSelectableByMouse);
    value->setWordWrap(true);
    auto* const title = new QLabel;
    keep_translated(*title, [title, label] { title->setText(tr(label)); });
    grid.addWidget(title, row, column, Qt::AlignTop);
    grid.addWidget(value, row, column + 1, Qt::AlignTop);
    return value;
}

void DetailsPanel::set_torrent(const Torrent* torrent) {
    const QString id = torrent != nullptr ? torrent->id : QString();
    if (id != id_ || torrent == nullptr) {
        id_ = id;
        files_->set_files({});
        show_peers({});
    }
    setEnabled(torrent != nullptr);
    if (torrent == nullptr) {
        error_label_->hide();
        name_->setText(tr("Select a torrent to see its details."));
        for (QLabel* const label :
             {state_, error_, folder_, downloaded_, uploaded_, ratio_, time_left_, added_, hash_}) {
            label->clear();
        }
        return;
    }
    const auto rate = [](qint64 bytes) {
        const QString text = rate_text(bytes);
        return text.isEmpty() ? text : tr(" at %1").arg(text);
    };
    name_->setText(display_text(torrent->name));
    state_->setText(state_text(*torrent));
    error_->setText(problem_text(torrent->error));
    error_->setVisible(!torrent->error.isEmpty());
    error_label_->setVisible(!torrent->error.isEmpty());
    folder_->setText(display_text(QDir::toNativeSeparators(torrent->folder)));
    downloaded_->setText(
        tr("%1 of %2").arg(size_text(torrent->done_bytes), size_text(torrent->total_bytes)) +
        rate(torrent->download_rate));
    uploaded_->setText(size_text(torrent->uploaded_bytes) + rate(torrent->upload_rate));
    ratio_->setText(QLocale().toString(torrent->ratio, 'f', 2));
    const QString left = duration_text(seconds_left(*torrent));
    time_left_->setText(left.isEmpty() ? QStringLiteral("–") : left);
    added_->setText(date_text(torrent->added_at));
    hash_->setText(torrent->id);
}

void DetailsPanel::set_files(const QString& id, const QList<File>& files) {
    if (id == id_) {
        files_->set_files(files);
    }
}

void DetailsPanel::set_peers(const QString& id, const QList<Peer>& peers) {
    if (id == id_) {
        show_peers(peers);
    }
}

void DetailsPanel::show_peers(const QList<Peer>& peers) {
    peers_->setRowCount(static_cast<int>(peers.size()));
    for (int row = 0; row < peers.size(); ++row) {
        const Peer& peer = peers.at(row);
        const QStringList cells = {peer.address, display_text(peer.client),
                                   percent_text(peer.progress), rate_text(peer.download_rate),
                                   rate_text(peer.upload_rate)};
        for (int column = 0; column < cells.size(); ++column) {
            QTableWidgetItem* item = peers_->item(row, column);
            if (item == nullptr) {
                item = new QTableWidgetItem;
                item->setTextAlignment((column < 2 ? Qt::AlignLeft : Qt::AlignRight) |
                                       Qt::AlignVCenter);
                peers_->setItem(row, column, item);
            }
            item->setText(cells.at(column));
        }
    }
}

} // namespace torrent::gui
