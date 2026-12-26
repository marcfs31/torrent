#include "gui/main_window.h"

#include "engine/engine.h"
#include "gui/add_dialog.h"
#include "gui/details_panel.h"
#include "gui/format.h"
#include "gui/icons.h"
#include "gui/language.h"
#include "gui/limits_dialog.h"
#include "gui/preferences.h"
#include "gui/problem_text.h"
#include "gui/progress_delegate.h"
#include "gui/settings_dialog.h"
#include "gui/theme.h"
#include "gui/update_check.h"
#include "web/web_link.h"

#include <QAction>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDragEnterEvent>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QToolBar>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <array>

namespace torrent::gui {

namespace {

constexpr std::array all_filters = {Filter::all, Filter::downloading, Filter::finished,
                                    Filter::paused, Filter::failed};

QString filter_name(Filter filter) {
    switch (filter) {
    case Filter::all:
        return MainWindow::tr("All");
    case Filter::downloading:
        return MainWindow::tr("Downloading");
    case Filter::finished:
        return MainWindow::tr("Finished");
    case Filter::paused:
        return MainWindow::tr("Paused");
    case Filter::failed:
        return MainWindow::tr("Failed");
    }
    return {};
}

// Links and .torrent files in something that was dropped on the window.
QStringList sources_in(const QMimeData& data) {
    QStringList sources;
    for (const QUrl& url : data.urls()) {
        if (url.isLocalFile() && url.path().endsWith(".torrent", Qt::CaseInsensitive)) {
            sources << url.toLocalFile();
        } else if (is_magnet(url.toString()) || is_web_link(url.toString())) {
            sources << url.toString(QUrl::FullyEncoded);
        }
    }
    const QString text = data.text().trimmed();
    if (sources.isEmpty() && (is_magnet(text) || is_web_link(text))) {
        sources << text;
    }
    return sources;
}

} // namespace

MainWindow::MainWindow(Backend& backend, QWidget* parent)
    : QMainWindow(parent), backend_(backend), model_(new TorrentModel(this)),
      shown_(new TorrentFilterModel(*model_, this)), list_(new QTreeView),
      filters_(new QListWidget), pages_(new QStackedWidget), empty_title_(new QLabel),
      empty_text_(new QLabel), empty_add_(new QPushButton), retry_(new QPushButton),
      details_(new DetailsPanel), sides_(new QSplitter(Qt::Horizontal)),
      stack_(new QSplitter(Qt::Vertical)), totals_(new QLabel), update_bar_(new QFrame),
      update_text_(new QLabel), rules_(new QLabel) {
    setWindowTitle(tr("Fors Torrent"));
    setAcceptDrops(true);
    resize(1280, 720);
    create_actions();
    create_list();
    create_update_bar();

    filters_->setObjectName("filters");
    filters_->setFrameShape(QFrame::NoFrame);
    for (std::size_t i = 0; i < all_filters.size(); ++i) {
        auto* const item = new QListWidgetItem(filters_);
        item->setSizeHint(QSize(0, filters_->fontMetrics().height() + 12));
    }
    filters_->setCurrentRow(0);
    connect(filters_, &QListWidget::currentRowChanged, this, [this](int row) {
        shown_->set_filter(all_filters.at(static_cast<std::size_t>(std::max(row, 0))));
        update_page();
    });

    auto* const empty = new QWidget;
    auto* const empty_layout = new QVBoxLayout(empty);
    empty_title_->setObjectName("emptyState");
    empty_title_->setAlignment(Qt::AlignCenter);
    QFont title = empty_title_->font();
    title.setPointSizeF(title.pointSizeF() * 1.4);
    empty_title_->setFont(title);
    empty_text_->setAlignment(Qt::AlignCenter);
    empty_text_->setTextFormat(Qt::PlainText);
    connect(empty_add_, &QPushButton::clicked, add_, &QAction::trigger);
    connect(retry_, &QPushButton::clicked, this, &MainWindow::retry);
    empty_layout->addStretch();
    empty_layout->addWidget(empty_title_);
    empty_layout->addWidget(empty_text_);
    empty_layout->addSpacing(8);
    empty_layout->addWidget(empty_add_, 0, Qt::AlignCenter);
    empty_layout->addWidget(retry_, 0, Qt::AlignCenter);
    empty_layout->addStretch();
    pages_->addWidget(empty);
    pages_->addWidget(list_);

    stack_->addWidget(pages_);
    stack_->addWidget(details_);
    stack_->setStretchFactor(0, 1);
    stack_->setChildrenCollapsible(false);
    stack_->setSizes({420, 220});
    sides_->addWidget(filters_);
    sides_->addWidget(stack_);
    sides_->setStretchFactor(1, 1);
    sides_->setChildrenCollapsible(false);
    sides_->setSizes({160, 1120});
    auto* const center = new QWidget;
    auto* const center_layout = new QVBoxLayout(center);
    center_layout->setContentsMargins(0, 0, 0, 0);
    center_layout->setSpacing(0);
    center_layout->addWidget(update_bar_);
    center_layout->addWidget(sides_, 1);
    setCentralWidget(center);
    rules_->setObjectName("rulesStatus");
    rules_->setTextFormat(Qt::PlainText);
    // Ignores the length of the text, so that a long one does not widen the window.
    rules_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    statusBar()->addWidget(rules_, 1);
    statusBar()->addPermanentWidget(totals_);
    restore_layout();

    connect(details_, &DetailsPanel::wanted_changed, &backend_, &Backend::set_wanted);
    connect(&backend_, &Backend::torrents_changed, this, &MainWindow::show_torrents);
    connect(&backend_, &Backend::files_changed, details_, &DetailsPanel::set_files);
    connect(&backend_, &Backend::peers_changed, details_, &DetailsPanel::set_peers);
    connect(&backend_, &Backend::rules_status_changed, this, &MainWindow::show_rules_status);
    connect(&backend_, &Backend::limits_received, this, &MainWindow::edit_limits);
    connect(&backend_, &Backend::connection_changed, this, [this](bool, const QString& problem) {
        problem_ = problem;
        update_page();
        update_actions();
        open_next_source();
    });
    connect(&backend_, &Backend::failed, this, &MainWindow::show_problem);
    keep_translated(*this, [this] {
        empty_add_->setText(tr("Add torrent…"));
        retry_->setText(tr("Try again"));
        show_torrents(QList<Torrent>(model_->torrents()));
        emit model_->headerDataChanged(Qt::Horizontal, 0, TorrentModel::column_count - 1);
        show_rules_status(backend_.rules_status());
    });
}

void MainWindow::create_actions() {
    add_ = new QAction(icon(Icon::add), QString(), this);
    add_->setShortcut(QKeySequence::Open);
    connect(add_, &QAction::triggered, this, &MainWindow::add_from_clipboard);
    resume_ = new QAction(icon(Icon::resume), QString(), this);
    connect(resume_, &QAction::triggered, this, [this] { backend_.resume(selected_ids()); });
    pause_ = new QAction(icon(Icon::pause), QString(), this);
    connect(pause_, &QAction::triggered, this, [this] { backend_.pause(selected_ids()); });
    remove_ = new QAction(icon(Icon::remove), QString(), this);
    connect(remove_, &QAction::triggered, this, &MainWindow::remove_selected);
    open_folder_ = new QAction(icon(Icon::folder), QString(), this);
    connect(open_folder_, &QAction::triggered, this, &MainWindow::open_folder);
    queue_ = new QMenu(this);
    QAction* const to_top = queue_->addAction(QString(), this, [this] { move_selected(0); });
    QAction* const up = queue_->addAction(
        QString(), this, [this] { move_selected(selected().first().queue_position - 1); });
    QAction* const down = queue_->addAction(
        QString(), this, [this] { move_selected(selected().first().queue_position + 1); });
    QAction* const to_bottom = queue_->addAction(
        QString(), this, [this] { move_selected(static_cast<int>(model_->torrents().size())); });
    limits_ = new QAction(this);
    connect(limits_, &QAction::triggered, this, [this] {
        const QString id = selected().first().id;
        limits_wanted_ = id; // its own copy, because edit_limits() clears this one
        backend_.ask_limits(id);
    });
    settings_ = new QAction(icon(Icon::settings), QString(), this);
    settings_->setShortcut(QKeySequence::Preferences);
    settings_->setMenuRole(QAction::PreferencesRole);
    connect(settings_, &QAction::triggered, this, &MainWindow::edit_settings);
    // Only in the list, so that Delete still works in text fields.
    remove_->setShortcut(QKeySequence::Delete);
    remove_->setShortcutContext(Qt::WidgetShortcut);
    list_->addAction(remove_);

    QMenu* const file = menuBar()->addMenu(QString());
    file->addAction(add_);
    file->addSeparator();
    file->addAction(settings_);
    file->addSeparator();
    QAction* const quit = file->addAction(QString());
    connect(quit, &QAction::triggered, qApp, &QCoreApplication::quit);
    quit->setShortcut(QKeySequence::Quit);
    quit->setMenuRole(QAction::QuitRole);

    QMenu* const torrent = menuBar()->addMenu(QString());
    torrent->addActions({resume_, pause_, open_folder_, queue_->menuAction(), limits_});
    torrent->addSeparator();
    torrent->addAction(remove_);

    help_ = menuBar()->addMenu(QString());
    QAction* const about = help_->addAction(QString(), this, &MainWindow::show_about);
    about->setMenuRole(QAction::AboutRole);
    QAction* const about_qt = help_->addAction(QString());
    about_qt->setMenuRole(QAction::AboutQtRole);
    connect(about_qt, &QAction::triggered, this, [this] { QMessageBox::aboutQt(this); });

    QToolBar* const bar = addToolBar(QString());
    bar->setObjectName("toolbar");
    bar->setMovable(false);
    bar->setIconSize(QSize(20, 20));
    bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    bar->addAction(add_);
    bar->addSeparator();
    bar->addActions({resume_, pause_, remove_});
    bar->addSeparator();
    bar->addAction(settings_);
    auto* const space = new QWidget;
    space->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    bar->addWidget(space);
    auto* const search = new QLineEdit;
    search->setObjectName("search");
    search->setClearButtonEnabled(true);
    search->setMaximumWidth(220);
    // Otherwise it has the focus when the window opens, and takes keys meant for the list.
    search->setFocusPolicy(Qt::ClickFocus);
    auto* const find = new QAction(this);
    find->setShortcut(QKeySequence::Find);
    connect(find, &QAction::triggered, search, [search] {
        search->setFocus();
        search->selectAll();
    });
    torrent->addSeparator();
    torrent->addAction(find);
    connect(search, &QLineEdit::textChanged, this, [this](const QString& text) {
        shown_->set_search(text);
        update_page();
    });
    bar->addWidget(search);
    // Without this the toolbar can be hidden from a menu, with no way to get it back.
    setContextMenuPolicy(Qt::NoContextMenu);
    keep_translated(*this, [=, this] {
        add_->setText(tr("&Add torrent…"));
        add_->setIconText(tr("Add"));
        resume_->setText(tr("&Resume"));
        pause_->setText(tr("&Pause"));
        remove_->setText(tr("Re&move…"));
        remove_->setIconText(tr("Remove"));
        open_folder_->setText(tr("Open &folder"));
        queue_->setTitle(tr("&Queue"));
        to_top->setText(tr("Move to the &top"));
        up->setText(tr("Move &up"));
        down->setText(tr("Move &down"));
        to_bottom->setText(tr("Move to the &bottom"));
        limits_->setText(tr("&Limits…"));
        settings_->setText(tr("&Settings…"));
        settings_->setIconText(tr("Settings"));
        file->setTitle(tr("&File"));
        quit->setText(tr("&Quit"));
        torrent->setTitle(tr("&Torrent"));
        find->setText(tr("&Find"));
        help_->setTitle(tr("&Help"));
        about->setText(tr("&About Fors Torrent"));
        about_qt->setText(tr("About &Qt"));
        bar->setWindowTitle(tr("Toolbar"));
        search->setPlaceholderText(tr("Search"));
    });
}

void MainWindow::create_list() {
    list_->setObjectName("torrents");
    list_->setModel(shown_);
    list_->setItemDelegateForColumn(
        TorrentModel::progress,
        new ProgressDelegate(TorrentModel::progress_role, TorrentModel::failed_role, list_));
    list_->setRootIsDecorated(false);
    list_->setUniformRowHeights(true);
    list_->setAlternatingRowColors(true);
    list_->setAllColumnsShowFocus(true);
    list_->setFrameShape(QFrame::NoFrame);
    list_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    list_->setSortingEnabled(true);
    list_->sortByColumn(TorrentModel::added, Qt::DescendingOrder);
    list_->header()->setStretchLastSection(false);
    const std::array widths = {205, 80, 150, 110, 90, 90, 90, 55, 55, 135, 55};
    for (int column = 0; column < TorrentModel::column_count; ++column) {
        list_->header()->resizeSection(column, widths.at(static_cast<std::size_t>(column)));
    }
    list_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(list_, &QWidget::customContextMenuRequested, this, [this](const QPoint& point) {
        if (list_->indexAt(point).isValid()) {
            auto* const menu = new QMenu(this);
            menu->setAttribute(Qt::WA_DeleteOnClose);
            menu->addActions({resume_, pause_, open_folder_, queue_->menuAction(), limits_});
            menu->addSeparator();
            menu->addAction(remove_);
            menu->popup(list_->viewport()->mapToGlobal(point));
        }
    });
    connect(list_, &QAbstractItemView::doubleClicked, this, &MainWindow::open_folder);
    connect(list_->selectionModel(), &QItemSelectionModel::selectionChanged, this,
            &MainWindow::selection_changed);
}

void MainWindow::create_update_bar() {
    update_bar_->setObjectName("updateBar");
    update_bar_->setAutoFillBackground(true);
    update_bar_->setBackgroundRole(QPalette::AlternateBase);
    update_text_->setTextFormat(Qt::PlainText);
    auto* const download = new QPushButton;
    auto* const dismiss = new QPushButton;
    dismiss->setObjectName("dismissUpdate");
    auto* const layout = new QHBoxLayout(update_bar_);
    layout->setContentsMargins(12, 6, 12, 6);
    layout->addWidget(update_text_, 1);
    layout->addWidget(download);
    layout->addWidget(dismiss);
    connect(download, &QPushButton::clicked, this,
            [] { QDesktopServices::openUrl(download_page()); });
    connect(dismiss, &QPushButton::clicked, this, [this] {
        UpdateCheck::dismiss(new_version_);
        update_bar_->hide();
    });
    keep_translated(*update_bar_, [this, download, dismiss] {
        update_text_->setText(tr("Version %1 is out. You have %2.")
                                  .arg(new_version_.toString(), TORRENT_APP_VERSION));
        download->setText(tr("Open download page"));
        dismiss->setText(tr("Dismiss"));
    });
    update_bar_->hide();
}

void MainWindow::show_updates(UpdateCheck& updates) {
    const auto tell = [this](QMessageBox::Icon kind, const QString& text) {
        auto* const box = new QMessageBox(kind, tr("Updates"), text, QMessageBox::Ok, this);
        box->setObjectName("updateBox");
        box->setTextFormat(Qt::PlainText);
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->open();
    };
    auto* const check = new QAction(this);
    keep_translated(*this, [check] { check->setText(tr("Check for &updates…")); });
    check->setObjectName("checkForUpdates");
    check->setMenuRole(QAction::ApplicationSpecificRole);
    help_->insertAction(help_->actions().value(0), check);
    connect(check, &QAction::triggered, &updates, &UpdateCheck::check_now);
    connect(&updates, &UpdateCheck::found, this, &MainWindow::show_new_version);
    connect(&updates, &UpdateCheck::up_to_date, this, [this, tell] {
        update_bar_->hide();
        tell(QMessageBox::Information,
             tr("There is no newer version. You have %1.").arg(TORRENT_APP_VERSION));
    });
    connect(&updates, &UpdateCheck::failed, this, [tell](const QString& reason) {
        tell(QMessageBox::Warning, tr("Could not check for updates.\n%1").arg(reason));
    });
}

void MainWindow::show_new_version(const QVersionNumber& version) {
    new_version_ = version;
    update_text_->setText(
        tr("Version %1 is out. You have %2.").arg(version.toString(), TORRENT_APP_VERSION));
    update_bar_->show();
}

void MainWindow::restore_layout() {
    const QSettings settings;
    restoreGeometry(settings.value("window/geometry").toByteArray());
    sides_->restoreState(settings.value("window/sides").toByteArray());
    stack_->restoreState(settings.value("window/stack").toByteArray());
    list_->header()->restoreState(settings.value("window/columns").toByteArray());
}

void MainWindow::closeEvent(QCloseEvent* event) {
    QSettings settings;
    settings.setValue("window/geometry", saveGeometry());
    settings.setValue("window/sides", sides_->saveState());
    settings.setValue("window/stack", stack_->saveState());
    settings.setValue("window/columns", list_->header()->saveState());
    QMainWindow::closeEvent(event);
    emit closed();
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    if (add_->isEnabled() && !sources_in(*event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
    }
}

void MainWindow::dropEvent(QDropEvent* event) {
    event->acceptProposedAction();
    for (const QString& source : sources_in(*event->mimeData())) {
        open_source(source);
    }
}

void MainWindow::show_torrents(const QList<Torrent>& torrents) {
    model_->set_torrents(torrents);
    qint64 down = 0;
    qint64 up = 0;
    std::array<int, all_filters.size()> counts{};
    for (const Torrent& torrent : torrents) {
        down += torrent.download_rate;
        up += torrent.upload_rate;
        for (std::size_t i = 0; i < all_filters.size(); ++i) {
            counts.at(i) += matches(all_filters.at(i), torrent) ? 1 : 0;
        }
    }
    for (std::size_t i = 0; i < all_filters.size(); ++i) {
        filters_->item(static_cast<int>(i))
            ->setText(tr("%1 (%2)").arg(filter_name(all_filters.at(i))).arg(counts.at(i)));
    }
    totals_->setText(tr("Download %1/s   Upload %2/s").arg(size_text(down), size_text(up)));
    // A torrent can leave the current filter, so the selection may have changed too.
    selection_changed();
    update_page();
}

QList<Torrent> MainWindow::selected() const {
    QList<Torrent> result;
    for (const QModelIndex& index : list_->selectionModel()->selectedRows()) {
        result.append(model_->at(shown_->mapToSource(index).row()));
    }
    return result;
}

QStringList MainWindow::selected_ids() const {
    QStringList ids;
    for (const Torrent& torrent : selected()) {
        ids << torrent.id;
    }
    return ids;
}

void MainWindow::selection_changed() {
    const QList<Torrent> torrents = selected();
    const Torrent* const torrent = torrents.size() == 1 ? &torrents.first() : nullptr;
    details_->set_torrent(torrent);
    const QString id = torrent != nullptr ? torrent->id : QString();
    if (id != watched_) {
        watched_ = id;
        backend_.watch(id);
    }
    update_actions();
}

void MainWindow::update_page() {
    const bool connected = backend_.is_connected();
    const bool any = !model_->torrents().isEmpty();
    details_->setVisible(any);
    pages_->setCurrentIndex(shown_->rowCount() > 0 ? 1 : 0);
    empty_add_->setVisible(connected && !any);
    retry_->setVisible(!connected && !problem_.isEmpty());
    if (!connected) {
        empty_title_->setText(problem_.isEmpty() ? tr("Connecting…") : tr("Not connected"));
        empty_text_->setText(problem_text(problem_));
    } else if (!any) {
        empty_title_->setText(tr("No torrents yet"));
        empty_text_->setText(
            tr("Add a magnet link, a web link or a .torrent file, or drop one here."));
    } else {
        empty_title_->setText(tr("Nothing to show"));
        empty_text_->setText(tr("No torrent matches this filter and search."));
    }
}

void MainWindow::update_actions() {
    const bool connected = backend_.is_connected();
    const QList<Torrent> torrents = selected();
    const auto stopped = [](const Torrent& torrent) {
        return torrent.state == State::paused || torrent.state == State::failed;
    };
    add_->setEnabled(connected);
    settings_->setEnabled(connected);
    resume_->setEnabled(connected && std::any_of(torrents.begin(), torrents.end(), stopped));
    pause_->setEnabled(connected && !std::all_of(torrents.begin(), torrents.end(), stopped));
    remove_->setEnabled(connected && !torrents.isEmpty());
    open_folder_->setEnabled(torrents.size() == 1);
    queue_->setEnabled(connected && torrents.size() == 1 && torrents.first().queue_position >= 0);
    limits_->setEnabled(connected && torrents.size() == 1);
}

void MainWindow::add_from_clipboard() {
    if (adding_) { // the tray menu still works while a dialog is open
        return;
    }
    const QString text = QGuiApplication::clipboard()->text().trimmed();
    // Any other web link is more likely to be there for something else.
    const bool usable =
        is_magnet(text) ||
        (is_web_link(text) && QUrl(text).path().endsWith(".torrent", Qt::CaseInsensitive));
    open_add_dialog(usable ? text : QString());
}

void MainWindow::open_add_dialog(const QString& source) {
    auto* const dialog = new AddDialog(backend_, source, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, [this, dialog] { backend_.add(dialog->request()); });
    // Queued, so that the next one opens after this one is gone.
    connect(
        dialog, &QDialog::finished, this,
        [this] {
            adding_.clear();
            open_next_source();
        },
        Qt::QueuedConnection);
    adding_ = dialog;
    dialog->open();
}

void MainWindow::open_source(const QString& source) {
    sources_ << source;
    if (!backend_.is_connected() && !problem_.isEmpty()) {
        retry();
    }
    open_next_source();
}

void MainWindow::open_next_source() {
    if (backend_.is_connected() && !adding_ && !sources_.isEmpty()) {
        open_add_dialog(sources_.takeFirst());
    }
}

void MainWindow::show_problem(const QString& message) {
    auto* const box = new QMessageBox(QMessageBox::Warning, tr("Fors Torrent"),
                                      problem_text(message), QMessageBox::Ok, this);
    box->setTextFormat(Qt::PlainText);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->open();
}

void MainWindow::retry() {
    problem_.clear();
    update_page();
    backend_.start();
}

void MainWindow::bring_to_front() {
    setWindowState(windowState() & ~Qt::WindowMinimized);
    show();
    raise();
    activateWindow();
}

void MainWindow::remove_selected() {
    const QList<Torrent> torrents = selected();
    if (torrents.isEmpty()) {
        return;
    }
    const QString question =
        torrents.size() == 1
            ? tr("Remove \"%1\" from the list?").arg(display_text(torrents.first().name))
            : tr("Remove %1 torrents from the list?").arg(torrents.size());
    auto* const box =
        new QMessageBox(QMessageBox::Question, tr("Remove"), question, QMessageBox::Cancel, this);
    box->setObjectName("removeBox");
    box->setTextFormat(Qt::PlainText);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setCheckBox(new QCheckBox(tr("Also delete the downloaded files")));
    QPushButton* const remove = box->addButton(tr("Remove"), QMessageBox::AcceptRole);
    box->setDefaultButton(QMessageBox::Cancel);
    // The list can change while the question is open, so remember what it was about.
    connect(remove, &QPushButton::clicked, this, [this, box, ids = selected_ids()] {
        backend_.remove(ids, box->checkBox()->isChecked());
    });
    box->open();
}

void MainWindow::move_selected(int position) {
    int length = 0;
    for (const Torrent& torrent : model_->torrents()) {
        length += torrent.queue_position >= 0 ? 1 : 0;
    }
    const Torrent torrent = selected().first();
    const int place = std::clamp(position, 0, std::max(length - 1, 0));
    if (place != torrent.queue_position) {
        backend_.move_in_queue(torrent.id, place);
    }
}

void MainWindow::edit_limits(const QString& id, const TorrentLimits& limits) {
    const Torrent* const torrent = model_->find(id);
    if (id != limits_wanted_ || torrent == nullptr) {
        return;
    }
    limits_wanted_.clear();
    auto* const dialog = new LimitsDialog(torrent->name, limits, backend_.settings().seeding, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, [this, dialog, id, limits] {
        if (dialog->limits() != limits) {
            backend_.set_limits(id, dialog->limits());
        }
    });
    dialog->open();
}

void MainWindow::show_rules_status(const RulesStatus& status) {
    QStringList parts;
    if (status.paused) {
        parts << tr("The schedule has paused all transfers.");
    }
    if (!status.watched_folder_problem.isEmpty()) {
        parts << tr("Watched folder: %1").arg(problem_text(status.watched_folder_problem));
    }
    const QString text = parts.join(" ");
    rules_->setText(text);
    rules_->setToolTip(text.toHtmlEscaped());
}

void MainWindow::open_folder() {
    const QList<Torrent> torrents = selected();
    if (torrents.size() == 1) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(torrents.first().folder));
    }
}

void MainWindow::edit_settings() {
    auto* const dialog = new SettingsDialog(backend_.settings(), load_preferences(), this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, [this, dialog] {
        if (dialog->settings() != backend_.settings()) {
            backend_.save_settings(dialog->settings());
        }
        apply_language(dialog->preferences().language);
        if (!save_preferences(dialog->preferences())) {
            show_problem(tr("Could not change whether Fors Torrent starts at login."));
        }
        apply_theme(dialog->preferences().theme);
    });
    dialog->open();
}

void MainWindow::show_about() {
    QMessageBox::about(
        this, tr("About Fors Torrent"),
        tr("<h3>Fors Torrent %1</h3>"
           "<p>Copyright © 2026 Marc Fors. All rights reserved.</p>"
           "<p>Uses the Qt %2 libraries under the GNU LGPL version 3, and libtorrent %3.</p>"
           "<p>The licenses folder installed with the app has the full license texts.</p>")
            .arg(QStringLiteral(TORRENT_APP_VERSION), QString::fromLatin1(qVersion()),
                 QString::fromStdString(Engine::library_version())));
}

} // namespace torrent::gui
