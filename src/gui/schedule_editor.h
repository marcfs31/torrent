#pragma once

#include "gui/limit_boxes.h"

#include <QDialog>
#include <QWidget>

#include <array>

class QCheckBox;
class QPushButton;
class QRadioButton;
class QTimeEdit;
class QTreeWidget;

namespace torrent::gui {

// "Mon - Fri" or "Every day"
QString days_text(const QList<int>& days);

// One entry of the schedule.
class ScheduleEntryDialog : public QDialog {
    Q_OBJECT

public:
    explicit ScheduleEntryDialog(const ScheduleEntry& entry, QWidget* parent = nullptr);

    [[nodiscard]] ScheduleEntry entry() const;

private:
    std::array<QCheckBox*, 7> days_{};
    QTimeEdit* from_;
    QTimeEdit* to_;
    QRadioButton* pause_;
    SpeedLimitBox* download_limit_;
    SpeedLimitBox* upload_limit_;
};

// The list of entries, with buttons to change it.
class ScheduleEditor : public QWidget {
    Q_OBJECT

public:
    explicit ScheduleEditor(const QList<ScheduleEntry>& schedule, QWidget* parent = nullptr);

    [[nodiscard]] const QList<ScheduleEntry>& schedule() const { return schedule_; }

private:
    void show_entries(int selected);
    void update_buttons();
    // Opens the dialog for the entry at this place, or for a new one.
    void edit(int place);
    void move(int by);
    [[nodiscard]] int selected() const;

    QList<ScheduleEntry> schedule_;
    QTreeWidget* list_;
    QPushButton* edit_;
    QPushButton* remove_;
    QPushButton* up_;
    QPushButton* down_;
};

} // namespace torrent::gui
