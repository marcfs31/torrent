#pragma once

#include "gui/backend.h"
#include "gui/torrent_model.h"

#include <QMainWindow>
#include <QPointer>
#include <QVersionNumber>

class QAction;
class QFrame;
class QLabel;
class QListWidget;
class QMenu;
class QPushButton;
class QSplitter;
class QStackedWidget;
class QTreeView;

namespace torrent::gui {

class AddDialog;
class DetailsPanel;
class UpdateCheck;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(Backend& backend, QWidget* parent = nullptr);

    // Opens the add dialog. The source can be empty.
    void open_add_dialog(const QString& source);
    // Opens it for a magnet link or .torrent file, once there is a connection and the dialog
    // before it is closed.
    void open_source(const QString& source);
    void add_from_clipboard();
    // Shows the window if it was closed or minimized.
    void bring_to_front();
    // Shows what this finds, and adds a menu item that looks right away.
    void show_updates(UpdateCheck& updates);

signals:
    void closed();

protected:
    void closeEvent(QCloseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    void create_actions();
    void create_list();
    void create_update_bar();
    void restore_layout();
    void show_torrents(const QList<Torrent>& torrents);
    void selection_changed();
    void update_page();
    void update_actions();
    void show_problem(const QString& message);
    void retry();
    void open_next_source();
    void remove_selected();
    // Moves the selected download. The place is limited to the length of the queue.
    void move_selected(int position);
    void edit_limits(const QString& id, const TorrentLimits& limits);
    void show_rules_status(const RulesStatus& status);
    void open_folder();
    void edit_settings();
    void show_about();
    void show_new_version(const QVersionNumber& version);
    [[nodiscard]] QList<Torrent> selected() const;
    [[nodiscard]] QStringList selected_ids() const;

    Backend& backend_;
    TorrentModel* model_;
    TorrentFilterModel* shown_;
    QTreeView* list_;
    QListWidget* filters_;
    QStackedWidget* pages_;
    QLabel* empty_title_;
    QLabel* empty_text_;
    QPushButton* empty_add_;
    QPushButton* retry_;
    DetailsPanel* details_;
    QSplitter* sides_;
    QSplitter* stack_;
    QLabel* totals_;
    QFrame* update_bar_;
    QLabel* update_text_;
    QLabel* rules_;
    QAction* add_ = nullptr;
    QAction* resume_ = nullptr;
    QAction* pause_ = nullptr;
    QAction* remove_ = nullptr;
    QAction* open_folder_ = nullptr;
    QMenu* queue_ = nullptr;
    QMenu* help_ = nullptr;
    QAction* limits_ = nullptr;
    QAction* settings_ = nullptr;
    QStringList sources_; // waiting for open_next_source()
    QPointer<AddDialog> adding_;
    QString limits_wanted_; // the torrent whose limits should open once they arrive
    QString watched_;
    QVersionNumber new_version_; // what the update bar is about
    QString problem_;            // why there is no connection
};

} // namespace torrent::gui
