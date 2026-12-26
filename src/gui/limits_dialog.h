#pragma once

#include "gui/limit_boxes.h"

#include <QDialog>

class QCheckBox;

namespace torrent::gui {

// The speed and seeding limits of one torrent.
class LimitsDialog : public QDialog {
    Q_OBJECT

public:
    // `general` are the seeding limits that the torrent follows without its own.
    LimitsDialog(const QString& name, const TorrentLimits& limits, const SeedingLimits& general,
                 QWidget* parent = nullptr);

    [[nodiscard]] TorrentLimits limits() const;

private:
    SpeedLimitBox* download_limit_;
    SpeedLimitBox* upload_limit_;
    QCheckBox* own_seeding_;
    SeedingLimitsEdit* seeding_;
};

} // namespace torrent::gui
