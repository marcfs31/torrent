#include "gui/limit_boxes.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QHBoxLayout>

#include <algorithm>
#include <limits>

namespace torrent::gui {

namespace {

constexpr int hour = 60;
constexpr int day = 24 * hour;

int to_kib(int bytes) {
    return bytes / 1024 + (bytes % 1024 > 0 ? 1 : 0);
}

} // namespace

SpeedLimitBox::SpeedLimitBox(int bytes, QWidget* parent) : QSpinBox(parent), before_(bytes) {
    setRange(0, 2'000'000); // in bytes this still fits in an int
    setSingleStep(100);
    setGroupSeparatorShown(true);
    setSuffix(tr(" KiB/s"));
    setSpecialValueText(tr("No limit"));
    setValue(to_kib(bytes));
}

int SpeedLimitBox::limit() const {
    return value() == to_kib(before_) ? before_ : value() * 1024;
}

SeedingLimitsEdit::SeedingLimitsEdit(const SeedingLimits& limits, QWidget* parent)
    : QWidget(parent), before_(limits), use_ratio_(new QCheckBox(tr("Stop at a &ratio of"))),
      ratio_(new QDoubleSpinBox), use_time_(new QCheckBox(tr("Stop &after"))), time_(new QSpinBox),
      unit_(new QComboBox) {
    use_ratio_->setObjectName("useRatio");
    ratio_->setObjectName("ratio");
    use_time_->setObjectName("useTime");
    time_->setObjectName("time");
    ratio_->setRange(0, 9999);
    ratio_->setSingleStep(0.1);
    ratio_->setValue(limits.ratio.value_or(2));
    ratio_->setToolTip(tr("Uploaded data compared to the size of the download."));
    ratio_->setAccessibleName(tr("Seeding ratio"));
    use_ratio_->setChecked(limits.ratio.has_value());

    unit_->addItem(tr("minutes"), 1);
    unit_->addItem(tr("hours"), hour);
    unit_->addItem(tr("days"), day);
    unit_->setAccessibleName(tr("Unit of the seeding time"));
    const int minutes = limits.minutes.value_or(day);
    const int unit = minutes == 0 || minutes % hour != 0 ? 1 : minutes % day != 0 ? hour : day;
    unit_->setCurrentIndex(unit_->findData(unit));
    time_->setRange(0, 1'000'000);
    time_->setValue(minutes / unit);
    time_->setAccessibleName(tr("Seeding time"));
    use_time_->setChecked(limits.minutes.has_value());

    auto* const time_row = new QHBoxLayout;
    time_row->addWidget(time_);
    time_row->addWidget(unit_);
    auto* const layout = new QGridLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(use_ratio_, 0, 0);
    layout->addWidget(ratio_, 0, 1);
    layout->addWidget(use_time_, 1, 0);
    layout->addLayout(time_row, 1, 1);
    layout->setColumnStretch(2, 1);

    const auto update = [this] {
        ratio_->setEnabled(use_ratio_->isChecked());
        time_->setEnabled(use_time_->isChecked());
        unit_->setEnabled(use_time_->isChecked());
    };
    connect(use_ratio_, &QCheckBox::toggled, this, update);
    connect(use_time_, &QCheckBox::toggled, this, update);
    update();
}

int SeedingLimitsEdit::minutes() const {
    const qint64 minutes = qint64{time_->value()} * unit_->currentData().toInt();
    return static_cast<int>(std::min<qint64>(minutes, std::numeric_limits<int>::max()));
}

SeedingLimits SeedingLimitsEdit::limits() const {
    SeedingLimits limits;
    if (use_ratio_->isChecked()) {
        limits.ratio = ratio_->value();
        // The box shows two decimals, and should not round a limit that nobody changed.
        if (before_.ratio && qAbs(*before_.ratio - ratio_->value()) < 0.00501) {
            limits.ratio = before_.ratio;
        }
    }
    if (use_time_->isChecked()) {
        limits.minutes = minutes();
    }
    return limits;
}

} // namespace torrent::gui
