#pragma once

#include "gui/backend.h"
#include "gui/preferences.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QSpinBox;

namespace torrent::gui {

class ScheduleEditor;
class SeedingLimitsEdit;
class SpeedLimitBox;

class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    SettingsDialog(const Settings& settings, const Preferences& preferences,
                   QWidget* parent = nullptr);

    [[nodiscard]] Settings settings() const;
    [[nodiscard]] Preferences preferences() const;

private:
    Settings before_;
    QLineEdit* folder_;
    QLineEdit* watched_folder_;
    SpeedLimitBox* download_limit_;
    SpeedLimitBox* upload_limit_;
    ScheduleEditor* schedule_;
    QSpinBox* max_downloads_;
    QSpinBox* max_seeds_;
    SeedingLimitsEdit* seeding_;
    QSpinBox* port_;
    QCheckBox* discovery_;
    QComboBox* language_;
    QComboBox* theme_;
    QCheckBox* start_at_login_;
    QCheckBox* keep_in_tray_;
    QCheckBox* notify_;
    QCheckBox* look_for_updates_;
};

} // namespace torrent::gui
