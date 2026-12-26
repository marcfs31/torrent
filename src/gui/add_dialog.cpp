#include "gui/add_dialog.h"

#include "gui/file_tree.h"
#include "gui/format.h"
#include "gui/problem_text.h"
#include "web/web_link.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QStorageInfo>
#include <QVBoxLayout>

namespace torrent::gui {

namespace {

// Free space where a folder is, or will be created. -1 if that is not known.
qint64 free_bytes(const QString& folder) {
    QDir dir(folder);
    while (!dir.exists()) {
        const QString parent = QFileInfo(dir.absolutePath()).path();
        if (parent == dir.absolutePath()) {
            return -1;
        }
        dir.setPath(parent);
    }
    return QStorageInfo(dir).bytesAvailable();
}

bool is_link(const QString& source) {
    return is_magnet(source) || is_web_link(source);
}

} // namespace

AddDialog::AddDialog(Backend& backend, const QString& source, QWidget* parent)
    : QDialog(parent), backend_(backend), source_(new QLineEdit), folder_(new QLineEdit),
      name_(new QLabel), message_(new QLabel), summary_(new QLabel), pages_(new QStackedWidget),
      files_(new FileTree(FileTree::Mode::choose)), all_(new QPushButton(tr("Select all"))),
      none_(new QPushButton(tr("Select none"))), start_(new QCheckBox(tr("Start right away"))),
      add_(nullptr) {
    setWindowTitle(tr("Add torrent"));
    resize(640, 520);

    source_->setObjectName("source");
    source_->setPlaceholderText(tr("Magnet link, web link or .torrent file"));
    source_->setClearButtonEnabled(true);
    folder_->setObjectName("folder");
    folder_->setText(QDir::toNativeSeparators(backend.settings().download_folder));
    // A torrent chooses its own name, so it must not be read as HTML.
    name_->setTextFormat(Qt::PlainText);
    name_->setWordWrap(true);
    QFont bold = name_->font();
    bold.setBold(true);
    name_->setFont(bold);
    message_->setObjectName("message");
    message_->setTextFormat(Qt::PlainText);
    message_->setAlignment(Qt::AlignCenter);
    message_->setWordWrap(true);
    summary_->setObjectName("summary");
    summary_->setTextFormat(Qt::PlainText);
    start_->setChecked(true);

    auto* const open = new QPushButton(tr("Choose file…"));
    auto* const change = new QPushButton(tr("Change…"));
    auto* const source_row = new QHBoxLayout;
    source_row->addWidget(source_);
    source_row->addWidget(open);
    auto* const folder_row = new QHBoxLayout;
    folder_row->addWidget(folder_);
    folder_row->addWidget(change);
    auto* const form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    form->addRow(tr("&Torrent:"), source_row);
    form->addRow(tr("&Save to:"), folder_row);
    // The rows hold layouts, so the labels need to be told which field they belong to.
    qobject_cast<QLabel*>(form->labelForField(source_row))->setBuddy(source_);
    qobject_cast<QLabel*>(form->labelForField(folder_row))->setBuddy(folder_);

    auto* const file_page = new QWidget;
    auto* const file_layout = new QVBoxLayout(file_page);
    file_layout->setContentsMargins(0, 0, 0, 0);
    file_layout->addWidget(name_);
    file_layout->addWidget(files_);
    auto* const select_row = new QHBoxLayout;
    select_row->addWidget(all_);
    select_row->addWidget(none_);
    select_row->addStretch();
    select_row->addWidget(summary_);
    file_layout->addLayout(select_row);
    pages_->addWidget(message_);
    pages_->addWidget(file_page);

    auto* const buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    add_ = buttons->addButton(tr("Add"), QDialogButtonBox::AcceptRole);
    add_->setObjectName("add");
    add_->setDefault(true);
    auto* const bottom = new QHBoxLayout;
    bottom->addWidget(start_);
    bottom->addWidget(buttons);

    auto* const layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(pages_, 1);
    layout->addLayout(bottom);

    delay_.setSingleShot(true);
    delay_.setInterval(400);
    connect(&delay_, &QTimer::timeout, this, &AddDialog::load_preview);
    connect(source_, &QLineEdit::textChanged, this, &AddDialog::source_edited);
    connect(folder_, &QLineEdit::textChanged, this, [this] {
        update_summary();
        update_buttons();
    });
    connect(open, &QPushButton::clicked, this, &AddDialog::browse_source);
    connect(change, &QPushButton::clicked, this, &AddDialog::browse_folder);
    connect(all_, &QPushButton::clicked, this, [this] { files_->set_all_wanted(true); });
    connect(none_, &QPushButton::clicked, this, [this] { files_->set_all_wanted(false); });
    connect(files_, &FileTree::wanted_changed, this, [this] {
        update_summary();
        update_buttons();
    });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(&backend_, &Backend::previewed, this, [this](int request, const Preview& preview) {
        if (request == preview_) {
            preview_ = 0;
            show_preview(preview);
        }
    });
    connect(&backend_, &Backend::preview_failed, this, [this](int request, const QString& message) {
        if (request == preview_) {
            preview_ = 0;
            show_message(problem_text(message));
            update_buttons();
        }
    });

    source_edited();
    if (!source.isEmpty()) {
        source_->setText(source);
        delay_.stop();
        load_preview();
    }
}

AddDialog::~AddDialog() {
    stop_preview();
}

QString AddDialog::source() const {
    QString text = source_->text().trimmed();
    // Copying a path in a file manager can add quotes around it.
    if (text.size() > 1 && text.startsWith('"') && text.endsWith('"')) {
        text = text.mid(1, text.size() - 2);
    }
    return text;
}

AddRequest AddDialog::request() const {
    AddRequest request;
    request.source = is_link(source()) ? source() : QDir::fromNativeSeparators(source());
    request.folder = QDir::fromNativeSeparators(folder_->text().trimmed());
    request.paused = !start_->isChecked();
    if (has_files_) {
        request.wanted_files = files_->wanted();
    }
    return request;
}

void AddDialog::browse_source() {
    const QString path = QFileDialog::getOpenFileName(this, tr("Choose a .torrent file"), {},
                                                      tr("Torrent files (*.torrent)"));
    if (!path.isEmpty()) {
        source_->setText(QDir::toNativeSeparators(path));
    }
}

void AddDialog::browse_folder() {
    const QString path =
        QFileDialog::getExistingDirectory(this, tr("Choose a folder"), folder_->text());
    if (!path.isEmpty()) {
        folder_->setText(QDir::toNativeSeparators(path));
    }
}

void AddDialog::source_edited() {
    stop_preview();
    has_files_ = false;
    if (source().isEmpty()) {
        delay_.stop();
        show_message(tr("Paste a magnet link or a web link, or choose a .torrent file."));
    } else {
        delay_.start();
        show_message(tr("Reading…"));
    }
    update_buttons();
}

void AddDialog::load_preview() {
    stop_preview();
    preview_ = backend_.preview(request().source);
    if (is_magnet(source())) {
        show_message(tr("Getting the file list from other peers. This can take a few minutes.\n"
                        "You can add the torrent now to download all of its files."));
    } else if (is_web_link(source())) {
        show_message(tr("Downloading the .torrent file…"));
    }
    update_buttons();
}

void AddDialog::stop_preview() {
    if (preview_ != 0) {
        backend_.cancel_preview(preview_);
        preview_ = 0;
    }
}

void AddDialog::show_preview(const Preview& preview) {
    if (preview.already_added) {
        show_message(tr("This torrent is already in the list."));
        update_buttons();
        return;
    }
    has_files_ = true;
    name_->setText(display_text(preview.name));
    files_->set_files(preview.files);
    pages_->setCurrentIndex(1);
    update_summary();
    update_buttons();
}

void AddDialog::show_message(const QString& message) {
    message_->setText(message);
    pages_->setCurrentIndex(0);
}

void AddDialog::update_summary() {
    const qint64 free = free_bytes(folder_->text().trimmed());
    const qint64 wanted = files_->wanted_bytes();
    QString text = tr("%1 of %2 files, %3")
                       .arg(files_->wanted().size())
                       .arg(files_->file_count())
                       .arg(size_text(wanted));
    if (free >= 0) {
        text += wanted > free ? tr(" (only %1 free)").arg(size_text(free))
                              : tr(" (%1 free)").arg(size_text(free));
    }
    summary_->setText(text);
}

void AddDialog::update_buttons() {
    // A link can be added before its files are known.
    const bool ready =
        has_files_ ? !files_->wanted().isEmpty() : preview_ != 0 && is_link(source());
    add_->setEnabled(ready && !folder_->text().trimmed().isEmpty());
}

} // namespace torrent::gui
