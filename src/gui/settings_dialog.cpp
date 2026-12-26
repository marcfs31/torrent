#include "gui/settings_dialog.h"

#include "gui/language.h"
#include "gui/limit_boxes.h"
#include "gui/schedule_editor.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace torrent::gui {

namespace {

// The path in a folder field, or an empty text.
QString path_in(const QLineEdit& edit) {
    return QDir::fromNativeSeparators(edit.text().trimmed());
}

QSpinBox* count_box(int count) {
    auto* const box = new QSpinBox;
    box->setRange(0, 1000);
    box->setSpecialValueText(SettingsDialog::tr("No limit"));
    box->setValue(count);
    return box;
}

QLabel* hint_label(const QString& text) {
    auto* const hint = new QLabel(text);
    hint->setWordWrap(true);
    hint->setMinimumHeight(hint->heightForWidth(400));
    hint->setForegroundRole(QPalette::PlaceholderText);
    return hint;
}

} // namespace

SettingsDialog::SettingsDialog(const Settings& settings, const Preferences& preferences,
                               QWidget* parent)
    : QDialog(parent), before_(settings),
      folder_(new QLineEdit(QDir::toNativeSeparators(settings.download_folder))),
      watched_folder_(new QLineEdit(QDir::toNativeSeparators(settings.watched_folder))),
      download_limit_(new SpeedLimitBox(settings.download_limit)),
      upload_limit_(new SpeedLimitBox(settings.upload_limit)),
      schedule_(new ScheduleEditor(settings.schedule)),
      max_downloads_(count_box(settings.max_active_downloads)),
      max_seeds_(count_box(settings.max_active_seeds)),
      seeding_(new SeedingLimitsEdit(settings.seeding)), port_(new QSpinBox),
      discovery_(new QCheckBox(tr("Find peers without a tracker"))), language_(new QComboBox),
      theme_(new QComboBox),
      start_at_login_(new QCheckBox(tr("Start when I &log in, without the window"))),
      keep_in_tray_(new QCheckBox(tr("&Keep running in the system tray when I close the window"))),
      notify_(new QCheckBox(tr("Show a &notification when a download finishes or fails"))),
      look_for_updates_(new QCheckBox(tr("Look for new &versions once a day"))) {
    setWindowTitle(tr("Settings"));
    setMinimumWidth(560);
    folder_->setObjectName("folder");
    watched_folder_->setObjectName("watchedFolder");
    watched_folder_->setPlaceholderText(tr("None"));
    download_limit_->setObjectName("downloadLimit");
    upload_limit_->setObjectName("uploadLimit");
    max_downloads_->setObjectName("maxDownloads");
    max_seeds_->setObjectName("maxSeeds");

    auto* const tabs = new QTabWidget;
    const auto add_tab = [tabs](const QString& name) {
        auto* const page = new QWidget;
        tabs->addTab(page, name);
        return new QVBoxLayout(page);
    };
    // A field for a folder, with a button that opens the system's folder window.
    const auto add_folder_row = [this](QFormLayout* form, const QString& label, QLineEdit* edit) {
        auto* const change = new QPushButton(tr("Change…"));
        change->setAutoDefault(false);
        auto* const row = new QHBoxLayout;
        row->addWidget(edit);
        row->addWidget(change);
        form->addRow(label, row);
        qobject_cast<QLabel*>(form->labelForField(row))->setBuddy(edit);
        connect(change, &QPushButton::clicked, this, [this, edit] {
            const QString path =
                QFileDialog::getExistingDirectory(this, tr("Choose a folder"), edit->text());
            if (!path.isEmpty()) {
                edit->setText(QDir::toNativeSeparators(path));
            }
        });
    };

    QVBoxLayout* const general = add_tab(tr("General"));
    auto* const downloads = new QGroupBox(tr("Downloads"));
    auto* const downloads_form = new QFormLayout(downloads);
    downloads_form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    add_folder_row(downloads_form, tr("&Save new torrents to:"), folder_);
    add_folder_row(downloads_form, tr("&Watched folder:"), watched_folder_);
    downloads_form->addRow(
        hint_label(tr("Adds every .torrent file that you put into the watched folder, and renames "
                      "the file to end in .added.")));
    general->addWidget(downloads);

    auto* const network = new QGroupBox(tr("Network"));
    auto* const network_form = new QFormLayout(network);
    port_->setRange(0, 65535);
    port_->setSpecialValueText(tr("Any free port"));
    port_->setValue(settings.listen_port);
    network_form->addRow(tr("&Port for incoming peers:"), port_);
    discovery_->setChecked(settings.discovery);
    network_form->addRow(discovery_);
    network_form->addRow(
        hint_label(tr("Uses DHT and your local network, and asks your router to open the port. "
                      "Magnet links without a tracker need this.")));
    general->addWidget(network);

    language_->setObjectName("language");
    language_->addItem(tr("Same as the system"), QString());
    for (const Language& language : languages()) {
        language_->addItem(QString::fromUtf8(language.name), QString(language.code));
    }
    language_->setCurrentIndex(std::max(language_->findData(preferences.language), 0));
    theme_->addItem(tr("Same as the system"), QVariant::fromValue(Theme::system));
    theme_->addItem(tr("Light"), QVariant::fromValue(Theme::light));
    theme_->addItem(tr("Dark"), QVariant::fromValue(Theme::dark));
    theme_->setCurrentIndex(static_cast<int>(preferences.theme));
    start_at_login_->setObjectName("startAtLogin");
    start_at_login_->setChecked(preferences.start_at_login);
    keep_in_tray_->setObjectName("keepInTray");
    keep_in_tray_->setChecked(preferences.keep_in_tray);
    notify_->setObjectName("notify");
    notify_->setChecked(preferences.notify);
    auto* const app = new QGroupBox(tr("App"));
    auto* const app_form = new QFormLayout(app);
    app_form->addRow(tr("Lan&guage:"), language_);
    app_form->addRow(tr("&Theme:"), theme_);
    app_form->setRowVisible(theme_, can_choose_theme());
    app_form->addRow(start_at_login_);
    app_form->addRow(keep_in_tray_);
    app_form->addRow(notify_);
    app_form->addRow(hint_label(tr("Closing the window never stops your downloads. Quit does.")));
    look_for_updates_->setObjectName("lookForUpdates");
    look_for_updates_->setChecked(preferences.look_for_updates);
    app_form->addRow(look_for_updates_);
    app_form->addRow(hint_label(tr("Asks GitHub, which sees your IP address and the version you "
                                   "have. Never installs anything.")));
    general->addWidget(app);
    general->addStretch();

    QVBoxLayout* const speed = add_tab(tr("Speed"));
    auto* const limits = new QGroupBox(tr("Usual limits"));
    auto* const limits_form = new QFormLayout(limits);
    limits_form->addRow(tr("&Download limit:"), download_limit_);
    limits_form->addRow(tr("&Upload limit:"), upload_limit_);
    speed->addWidget(limits);
    auto* const schedule = new QGroupBox(tr("Schedule"));
    auto* const schedule_layout = new QVBoxLayout(schedule);
    schedule_layout->addWidget(
        hint_label(tr("Replaces the usual limits at these times. When several entries match, the "
                      "first one applies.")));
    schedule_layout->addWidget(schedule_, 1);
    speed->addWidget(schedule, 1);

    QVBoxLayout* const queue = add_tab(tr("Queue and seeding"));
    auto* const active = new QGroupBox(tr("Queue"));
    auto* const active_form = new QFormLayout(active);
    active_form->addRow(tr("&Downloads at once:"), max_downloads_);
    active_form->addRow(tr("&Finished torrents seeding at once:"), max_seeds_);
    active_form->addRow(
        hint_label(tr("The others wait for their turn. Torrents that have not moved any data for "
                      "about a minute do not count.")));
    queue->addWidget(active);
    auto* const seeding = new QGroupBox(tr("Seeding"));
    auto* const seeding_layout = new QVBoxLayout(seeding);
    seeding_layout->addWidget(seeding_);
    seeding_layout->addWidget(
        hint_label(tr("The torrent is paused at whichever comes first. Resume it to keep "
                      "seeding.")));
    queue->addWidget(seeding);
    queue->addStretch();

    auto* const buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    auto* const layout = new QVBoxLayout(this);
    layout->addWidget(tabs);
    layout->addWidget(buttons);

    const auto check = [this, buttons] {
        const QString watched = path_in(*watched_folder_);
        buttons->button(QDialogButtonBox::Save)
            ->setEnabled(QDir::isAbsolutePath(path_in(*folder_)) &&
                         (watched.isEmpty() || QDir::isAbsolutePath(watched)));
    };
    connect(folder_, &QLineEdit::textChanged, this, check);
    connect(watched_folder_, &QLineEdit::textChanged, this, check);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

Settings SettingsDialog::settings() const {
    Settings settings = before_;
    settings.download_folder = path_in(*folder_);
    settings.watched_folder = path_in(*watched_folder_);
    settings.download_limit = download_limit_->limit();
    settings.upload_limit = upload_limit_->limit();
    settings.schedule = schedule_->schedule();
    settings.max_active_downloads = max_downloads_->value();
    settings.max_active_seeds = max_seeds_->value();
    settings.seeding = seeding_->limits();
    settings.listen_port = port_->value();
    settings.discovery = discovery_->isChecked();
    return settings;
}

Preferences SettingsDialog::preferences() const {
    Preferences preferences;
    preferences.language = language_->currentData().toString();
    preferences.theme = theme_->currentData().value<Theme>();
    preferences.start_at_login = start_at_login_->isChecked();
    preferences.keep_in_tray = keep_in_tray_->isChecked();
    preferences.notify = notify_->isChecked();
    preferences.look_for_updates = look_for_updates_->isChecked();
    return preferences;
}

} // namespace torrent::gui
