#pragma once

#include "gui/backend.h"

#include <QDialog>
#include <QTimer>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;

namespace torrent::gui {

class FileTree;

// Asks for a magnet link, web link or .torrent file, where to save it and which files to download.
class AddDialog : public QDialog {
    Q_OBJECT

public:
    AddDialog(Backend& backend, const QString& source, QWidget* parent = nullptr);
    ~AddDialog() override;

    [[nodiscard]] AddRequest request() const;

private:
    void browse_source();
    void browse_folder();
    void source_edited();
    void load_preview();
    void stop_preview();
    void show_preview(const Preview& preview);
    void show_message(const QString& message);
    void update_summary();
    void update_buttons();
    [[nodiscard]] QString source() const;

    Backend& backend_;
    QLineEdit* source_;
    QLineEdit* folder_;
    QLabel* name_;
    QLabel* message_;
    QLabel* summary_;
    QStackedWidget* pages_;
    FileTree* files_;
    QPushButton* all_;
    QPushButton* none_;
    QCheckBox* start_;
    QPushButton* add_;
    QTimer delay_;
    int preview_ = 0; // the request that is waiting for an answer, or 0
    bool has_files_ = false;
};

} // namespace torrent::gui
