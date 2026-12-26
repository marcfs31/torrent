#pragma once

#include "gui/backend.h"
#include "gui/theme.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QSpinBox;

namespace torrent::gui {

class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    SettingsDialog(const Settings& settings, Theme theme, QWidget* parent = nullptr);

    [[nodiscard]] Settings settings() const;
    [[nodiscard]] Theme theme() const;

private:
    Settings before_;
    QLineEdit* folder_;
    QSpinBox* download_limit_;
    QSpinBox* upload_limit_;
    QSpinBox* port_;
    QCheckBox* discovery_;
    QComboBox* theme_;
};

} // namespace torrent::gui
