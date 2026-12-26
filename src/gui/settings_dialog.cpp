#include "gui/settings_dialog.h"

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
#include <QVBoxLayout>

namespace torrent::gui {

namespace {

int to_kib(int bytes) {
    return bytes / 1024 + (bytes % 1024 > 0 ? 1 : 0);
}

// Keeps a limit that is not a whole number of KiB, unless the person changed it.
int limit_from(const QSpinBox& box, int before) {
    return box.value() == to_kib(before) ? before : box.value() * 1024;
}

// The service counts bytes, and people think in KiB.
QSpinBox* limit_box(int bytes) {
    auto* const box = new QSpinBox;
    box->setRange(0, 2'000'000); // in bytes this still fits in an int
    box->setSingleStep(100);
    box->setGroupSeparatorShown(true);
    box->setSuffix(SettingsDialog::tr(" KiB/s"));
    box->setSpecialValueText(SettingsDialog::tr("No limit"));
    box->setValue(to_kib(bytes));
    return box;
}

} // namespace

SettingsDialog::SettingsDialog(const Settings& settings, Theme theme, QWidget* parent)
    : QDialog(parent), before_(settings),
      folder_(new QLineEdit(QDir::toNativeSeparators(settings.download_folder))),
      download_limit_(limit_box(settings.download_limit)),
      upload_limit_(limit_box(settings.upload_limit)), port_(new QSpinBox),
      discovery_(new QCheckBox(tr("Find peers without a tracker"))), theme_(new QComboBox) {
    setWindowTitle(tr("Settings"));
    setMinimumWidth(480);
    folder_->setObjectName("folder");
    download_limit_->setObjectName("downloadLimit");
    upload_limit_->setObjectName("uploadLimit");

    auto* const downloads = new QGroupBox(tr("Downloads"));
    auto* const downloads_form = new QFormLayout(downloads);
    downloads_form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    auto* const change = new QPushButton(tr("Change…"));
    auto* const folder_row = new QHBoxLayout;
    folder_row->addWidget(folder_);
    folder_row->addWidget(change);
    downloads_form->addRow(tr("&Save new torrents to:"), folder_row);
    qobject_cast<QLabel*>(downloads_form->labelForField(folder_row))->setBuddy(folder_);

    auto* const speed = new QGroupBox(tr("Speed"));
    auto* const speed_form = new QFormLayout(speed);
    speed_form->addRow(tr("&Download limit:"), download_limit_);
    speed_form->addRow(tr("&Upload limit:"), upload_limit_);

    auto* const network = new QGroupBox(tr("Network"));
    auto* const network_form = new QFormLayout(network);
    port_->setRange(0, 65535);
    port_->setSpecialValueText(tr("Any free port"));
    port_->setValue(settings.listen_port);
    network_form->addRow(tr("&Port for incoming peers:"), port_);
    discovery_->setChecked(settings.discovery);
    network_form->addRow(discovery_);
    auto* const hint =
        new QLabel(tr("Uses DHT and your local network, and asks your router to open the port. "
                      "Magnet links without a tracker need this."));
    hint->setWordWrap(true);
    hint->setMinimumHeight(hint->heightForWidth(400));
    hint->setForegroundRole(QPalette::PlaceholderText);
    network_form->addRow(hint);

    auto* const layout = new QVBoxLayout(this);
    layout->addWidget(downloads);
    layout->addWidget(speed);
    layout->addWidget(network);

    theme_->addItem(tr("Same as the system"), QVariant::fromValue(Theme::system));
    theme_->addItem(tr("Light"), QVariant::fromValue(Theme::light));
    theme_->addItem(tr("Dark"), QVariant::fromValue(Theme::dark));
    theme_->setCurrentIndex(static_cast<int>(theme));
    auto* const window = new QGroupBox(tr("Window"));
    auto* const window_form = new QFormLayout(window);
    window_form->addRow(tr("&Theme:"), theme_);
    layout->addWidget(window);
    window->setVisible(can_choose_theme());

    auto* const buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    layout->addWidget(buttons);

    connect(change, &QPushButton::clicked, this, [this] {
        const QString path =
            QFileDialog::getExistingDirectory(this, tr("Choose a folder"), folder_->text());
        if (!path.isEmpty()) {
            folder_->setText(QDir::toNativeSeparators(path));
        }
    });
    connect(folder_, &QLineEdit::textChanged, this, [buttons](const QString& text) {
        buttons->button(QDialogButtonBox::Save)
            ->setEnabled(QDir::isAbsolutePath(QDir::fromNativeSeparators(text.trimmed())));
    });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

Settings SettingsDialog::settings() const {
    Settings settings = before_;
    settings.download_folder = QDir::fromNativeSeparators(folder_->text().trimmed());
    settings.download_limit = limit_from(*download_limit_, before_.download_limit);
    settings.upload_limit = limit_from(*upload_limit_, before_.upload_limit);
    settings.listen_port = port_->value();
    settings.discovery = discovery_->isChecked();
    return settings;
}

Theme SettingsDialog::theme() const {
    return theme_->currentData().value<Theme>();
}

} // namespace torrent::gui
