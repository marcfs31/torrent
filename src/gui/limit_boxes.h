#pragma once

#include "gui/backend.h"

#include <QSpinBox>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;

namespace torrent::gui {

// A speed limit in KiB per second. The service counts bytes, and people think in KiB.
class SpeedLimitBox : public QSpinBox {
    Q_OBJECT

public:
    explicit SpeedLimitBox(int bytes, QWidget* parent = nullptr);

    // In bytes per second. A limit that is not a whole number of KiB stays as it was, unless the
    // person changed it.
    [[nodiscard]] int limit() const;

private:
    int before_;
};

// Whether seeding stops at a ratio, after some time, or never.
class SeedingLimitsEdit : public QWidget {
    Q_OBJECT

public:
    explicit SeedingLimitsEdit(const SeedingLimits& limits, QWidget* parent = nullptr);

    [[nodiscard]] SeedingLimits limits() const;

private:
    [[nodiscard]] int minutes() const;

    SeedingLimits before_;
    QCheckBox* use_ratio_;
    QDoubleSpinBox* ratio_;
    QCheckBox* use_time_;
    QSpinBox* time_;
    QComboBox* unit_;
};

} // namespace torrent::gui
