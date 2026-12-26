#include "gui/schedule_editor.h"

#include "gui/format.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QRadioButton>
#include <QTimeEdit>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace torrent::gui {

namespace {

constexpr int whole_day = 24 * 60;

QString day_name(int day) {
    return QLocale().dayName(day + 1, QLocale::ShortFormat);
}

// The end of the day is shown as midnight.
QTime to_time(int minutes) {
    return QTime(0, 0).addSecs(minutes % whole_day * 60);
}

int to_minutes(const QTime& time) {
    return time.hour() * 60 + time.minute();
}

QString time_text(int minutes) {
    return QLocale().toString(to_time(minutes), QLocale::ShortFormat);
}

QString limit_text(int bytes) {
    return bytes > 0 ? rate_text(bytes) : ScheduleEditor::tr("no limit");
}

QString action_text(const ScheduleEntry& entry) {
    return entry.pause ? ScheduleEditor::tr("Pause everything")
                       : ScheduleEditor::tr("Download %1, upload %2")
                             .arg(limit_text(entry.download_limit), limit_text(entry.upload_limit));
}

} // namespace

QString days_text(const QList<int>& days) {
    QStringList parts;
    int count = 0;
    for (int day = 0; day < 7; ++day) {
        if (!days.contains(day)) {
            continue;
        }
        int last = day;
        while (last < 6 && days.contains(last + 1)) {
            ++last;
        }
        count += last - day + 1;
        parts << (last - day >= 2 ? ScheduleEditor::tr("%1 - %2").arg(day_name(day), day_name(last))
                  : last > day    ? day_name(day) + ", " + day_name(last)
                                  : day_name(day));
        day = last;
    }
    return count == 7 ? ScheduleEditor::tr("Every day") : parts.join(", ");
}

ScheduleEntryDialog::ScheduleEntryDialog(const ScheduleEntry& entry, QWidget* parent)
    : QDialog(parent), from_(new QTimeEdit(to_time(entry.start))),
      to_(new QTimeEdit(to_time(entry.end))), pause_(new QRadioButton(tr("&Pause everything"))),
      download_limit_(new SpeedLimitBox(entry.download_limit)),
      upload_limit_(new SpeedLimitBox(entry.upload_limit)) {
    setWindowTitle(tr("Schedule"));
    from_->setObjectName("from");
    to_->setObjectName("to");
    pause_->setObjectName("pause");
    download_limit_->setObjectName("downloadLimit");
    upload_limit_->setObjectName("uploadLimit");

    auto* const when = new QGroupBox(tr("When"));
    auto* const when_form = new QFormLayout(when);
    auto* const days = new QHBoxLayout;
    for (int day = 0; day < 7; ++day) {
        auto* const box = new QCheckBox(day_name(day));
        box->setObjectName(QStringLiteral("day%1").arg(day));
        box->setChecked(entry.days.contains(day));
        days_.at(static_cast<std::size_t>(day)) = box;
        days->addWidget(box);
    }
    when_form->addRow(tr("Days:"), days);
    when_form->addRow(tr("&From:"), from_);
    when_form->addRow(tr("&To:"), to_);
    auto* const next_day = new QLabel;
    next_day->setObjectName("nextDay");
    next_day->setForegroundRole(QPalette::PlaceholderText);
    when_form->addRow(QString(), next_day);

    auto* const what = new QGroupBox(tr("What"));
    auto* const what_layout = new QVBoxLayout(what);
    auto* const limit = new QRadioButton(tr("&Limit the speed"));
    auto* const limits = new QWidget;
    auto* const limits_form = new QFormLayout(limits);
    limits_form->addRow(tr("&Download limit:"), download_limit_);
    limits_form->addRow(tr("&Upload limit:"), upload_limit_);
    what_layout->addWidget(limit);
    what_layout->addWidget(limits);
    what_layout->addWidget(pause_);
    connect(pause_, &QRadioButton::toggled, limits, &QWidget::setDisabled);
    limit->setChecked(!entry.pause);
    pause_->setChecked(entry.pause);

    auto* const buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* const layout = new QVBoxLayout(this);
    layout->addWidget(when);
    layout->addWidget(what);
    layout->addWidget(buttons);

    const auto update = [this, next_day, buttons] {
        const ScheduleEntry entry = this->entry();
        next_day->setText(entry.end < entry.start                      ? tr("Ends on the next day.")
                          : entry.start == 0 && entry.end == whole_day ? tr("The whole day.")
                                                                       : QString());
        buttons->button(QDialogButtonBox::Ok)
            ->setEnabled(!entry.days.isEmpty() && entry.start != entry.end);
    };
    for (QCheckBox* const box : days_) {
        connect(box, &QCheckBox::toggled, this, update);
    }
    connect(from_, &QTimeEdit::timeChanged, this, update);
    connect(to_, &QTimeEdit::timeChanged, this, update);
    update();
}

ScheduleEntry ScheduleEntryDialog::entry() const {
    ScheduleEntry entry;
    for (int day = 0; day < 7; ++day) {
        if (days_.at(static_cast<std::size_t>(day))->isChecked()) {
            entry.days.append(day);
        }
    }
    entry.start = to_minutes(from_->time());
    const int end = to_minutes(to_->time());
    entry.end = end == 0 ? whole_day : end;
    entry.pause = pause_->isChecked();
    if (!entry.pause) {
        entry.download_limit = download_limit_->limit();
        entry.upload_limit = upload_limit_->limit();
    }
    return entry;
}

ScheduleEditor::ScheduleEditor(const QList<ScheduleEntry>& schedule, QWidget* parent)
    : QWidget(parent), schedule_(schedule), list_(new QTreeWidget),
      edit_(new QPushButton(tr("&Edit…"))), remove_(new QPushButton(tr("&Remove"))),
      up_(new QPushButton(tr("Move u&p"))), down_(new QPushButton(tr("Move d&own"))) {
    list_->setObjectName("schedule");
    list_->setHeaderLabels({tr("Days"), tr("Time"), tr("What")});
    list_->setRootIsDecorated(false);
    list_->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    list_->setMinimumHeight(110);
    auto* const add = new QPushButton(tr("&Add…"));
    add->setObjectName("addEntry");
    edit_->setObjectName("editEntry");
    remove_->setObjectName("removeEntry");
    up_->setObjectName("moveUp");
    down_->setObjectName("moveDown");

    auto* const buttons = new QVBoxLayout;
    for (QPushButton* const button : {add, edit_, remove_, up_, down_}) {
        button->setAutoDefault(false);
        buttons->addWidget(button);
    }
    buttons->addStretch();
    auto* const layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(list_, 1);
    layout->addLayout(buttons);

    connect(add, &QPushButton::clicked, this, [this] { edit(-1); });
    connect(edit_, &QPushButton::clicked, this, [this] { edit(selected()); });
    connect(list_, &QTreeWidget::itemDoubleClicked, this, [this] { edit(selected()); });
    connect(remove_, &QPushButton::clicked, this, [this] {
        const int place = selected();
        schedule_.removeAt(place);
        show_entries(std::min(place, static_cast<int>(schedule_.size()) - 1));
    });
    connect(up_, &QPushButton::clicked, this, [this] { move(-1); });
    connect(down_, &QPushButton::clicked, this, [this] { move(1); });
    connect(list_, &QTreeWidget::itemSelectionChanged, this, &ScheduleEditor::update_buttons);
    show_entries(-1);
}

int ScheduleEditor::selected() const {
    const QList<QTreeWidgetItem*> items = list_->selectedItems();
    return items.isEmpty() ? -1 : list_->indexOfTopLevelItem(items.first());
}

void ScheduleEditor::show_entries(int selected) {
    list_->clear();
    for (const ScheduleEntry& entry : std::as_const(schedule_)) {
        new QTreeWidgetItem(list_, {days_text(entry.days),
                                    tr("%1 - %2").arg(time_text(entry.start), time_text(entry.end)),
                                    action_text(entry)});
    }
    if (selected >= 0) {
        list_->setCurrentItem(list_->topLevelItem(selected));
    }
    update_buttons();
}

void ScheduleEditor::update_buttons() {
    const int place = selected();
    edit_->setEnabled(place >= 0);
    remove_->setEnabled(place >= 0);
    up_->setEnabled(place > 0);
    down_->setEnabled(place >= 0 && place + 1 < schedule_.size());
}

void ScheduleEditor::move(int by) {
    const int place = selected();
    schedule_.move(place, place + by);
    show_entries(place + by);
}

void ScheduleEditor::edit(int place) {
    ScheduleEntry entry;
    if (place >= 0) {
        entry = schedule_[place];
    } else {
        entry.days = {0, 1, 2, 3, 4};
        entry.start = 9 * 60;
        entry.end = 17 * 60;
    }
    auto* const dialog = new ScheduleEntryDialog(entry, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    // The list cannot change while the dialog is open, because the dialog blocks this window.
    connect(dialog, &QDialog::accepted, this, [this, dialog, place] {
        if (place >= 0) {
            schedule_[place] = dialog->entry();
            show_entries(place);
        } else {
            schedule_.append(dialog->entry());
            show_entries(static_cast<int>(schedule_.size()) - 1);
        }
    });
    dialog->open();
}

} // namespace torrent::gui
