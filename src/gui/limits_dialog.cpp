#include "gui/limits_dialog.h"

#include "gui/format.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QVBoxLayout>

namespace torrent::gui {

LimitsDialog::LimitsDialog(const QString& name, const TorrentLimits& limits,
                           const SeedingLimits& general, QWidget* parent)
    : QDialog(parent), download_limit_(new SpeedLimitBox(limits.download_limit)),
      upload_limit_(new SpeedLimitBox(limits.upload_limit)),
      own_seeding_(new QCheckBox(tr("Use &other limits than in the settings"))),
      seeding_(new SeedingLimitsEdit(limits.seeding.value_or(general))) {
    setWindowTitle(tr("Limits"));
    setMinimumWidth(400);
    download_limit_->setObjectName("downloadLimit");
    upload_limit_->setObjectName("uploadLimit");
    own_seeding_->setObjectName("ownSeeding");

    auto* const title = new QLabel(display_text(name));
    title->setTextFormat(Qt::PlainText);
    title->setWordWrap(true);

    auto* const speed = new QGroupBox(tr("Speed"));
    auto* const speed_form = new QFormLayout(speed);
    speed_form->addRow(tr("&Download limit:"), download_limit_);
    speed_form->addRow(tr("&Upload limit:"), upload_limit_);

    auto* const seeding = new QGroupBox(tr("Seeding"));
    auto* const seeding_layout = new QVBoxLayout(seeding);
    seeding_layout->addWidget(own_seeding_);
    seeding_layout->addWidget(seeding_);
    own_seeding_->setChecked(limits.seeding.has_value());
    seeding_->setEnabled(limits.seeding.has_value());
    connect(own_seeding_, &QCheckBox::toggled, seeding_, &QWidget::setEnabled);

    auto* const buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* const layout = new QVBoxLayout(this);
    layout->addWidget(title);
    layout->addWidget(speed);
    layout->addWidget(seeding);
    layout->addWidget(buttons);
}

TorrentLimits LimitsDialog::limits() const {
    TorrentLimits limits;
    limits.download_limit = download_limit_->limit();
    limits.upload_limit = upload_limit_->limit();
    if (own_seeding_->isChecked()) {
        limits.seeding = seeding_->limits();
    }
    return limits;
}

} // namespace torrent::gui
