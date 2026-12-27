#include "gui/add_dialog.h"
#include "gui/details_panel.h"
#include "gui/file_tree.h"
#include "gui/format.h"
#include "gui/language.h"
#include "gui/limits_dialog.h"
#include "gui/main_window.h"
#include "gui/sample_backend.h"
#include "gui/schedule_editor.h"
#include "gui/service_backend.h"
#include "gui/settings_dialog.h"
#include "gui/theme.h"
#include "gui/torrent_model.h"
#include "protocol/json.h"
#include "protocol/location.h"

#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QDeadlineTimer>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QSpinBox>
#include <QStyleHints>
#include <QTemporaryDir>
#include <QTimeEdit>
#include <QTreeView>
#include <QTreeWidget>

#include <algorithm>
#include <cmath>
#include <functional>

using namespace torrent::gui;

int main(int argc, char** argv) {
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    qputenv("TORRENT_SERVICE", TORRENT_SERVICE_PROGRAM);
    const QApplication app(argc, argv);
    QApplication::setApplicationName("torrent-tests");
    QApplication::setOrganizationName("torrent-tests");
    // Keeps the tests away from the settings of the person running them.
    const QTemporaryDir settings;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    // Not the language of the person running them, because the tests compare texts.
    apply_language("en");
    return Catch::Session().run(argc, argv);
}

namespace {

const QString magnet = "magnet:?xt=urn:btih:0123456789012345678901234567890123456789&dn=Sample";

Torrent make_torrent(const QString& id, State state = State::downloading) {
    Torrent torrent;
    torrent.id = id;
    torrent.name = "Name of " + id;
    torrent.state = state;
    return torrent;
}

QAction* action(const MainWindow& window, const QString& text) {
    const auto actions = window.findChildren<QAction*>();
    // Not iconText() alone: whether it keeps a "…" at the end depends on the Qt version.
    const auto found = std::find_if(actions.begin(), actions.end(), [&](const QAction* a) {
        return a->iconText().remove("…") == text;
    });
    REQUIRE(found != actions.end());
    return *found;
}

// The window with the sample torrents, and the parts of it that tests use.
struct Fixture {
    SampleBackend backend;
    MainWindow window{backend};
    QTreeView* list = window.findChild<QTreeView*>("torrents");

    Fixture() {
        backend.set_connected(true);
        window.show();
    }

    void select(const QString& name) const {
        const auto found = list->model()->match(list->model()->index(0, 0), Qt::DisplayRole, name);
        REQUIRE(found.size() == 1);
        list->setCurrentIndex(found.first());
    }

    [[nodiscard]] Torrent torrent(const QString& name) const {
        for (const Torrent& torrent : backend.torrents()) {
            if (torrent.name == name) {
                return torrent;
            }
        }
        return {};
    }
};

// Answers like the background service, with one torrent that has two files.
class FakeService {
public:
    FakeService() {
        torrent_.id = "a";
        torrent_.name = "From the service";
        settings_.download_folder = "/downloads";
        REQUIRE(server_.listen(torrent::socket_name(folder_.path())));
        QObject::connect(&server_, &QLocalServer::newConnection, &server_, [this] {
            socket_ = server_.nextPendingConnection();
            QObject::connect(socket_, &QLocalSocket::readyRead, socket_, [this] {
                while (socket_->canReadLine()) {
                    answer(QJsonDocument::fromJson(socket_->readLine()).object());
                }
            });
        });
    }

    [[nodiscard]] torrent::Client::Options options() const {
        return {.start_service = false, .data_folder = folder_.path()};
    }
    void send(const QJsonObject& message) const {
        socket_->write(QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n');
    }
    void drop() const { socket_->abort(); }

    QString refuse; // a method that fails
    QJsonObject last_wanted;
    bool hold_wanted = false; // do not answer set_wanted_files

private:
    void answer(const QJsonObject& request) {
        const QString method = request.value("method").toString();
        if (method == refuse) {
            send({{"id", request.value("id")},
                  {"error", QJsonObject{{"code", "failed"}, {"message", "Refused."}}}});
            return;
        }
        QJsonObject result;
        if (method == "hello") {
            torrent::api::ServiceInfo info;
            info.protocol = torrent::api::protocol_version;
            result = to_json(info);
        } else if (method == "settings") {
            result = to_json(settings_);
        } else if (method == "subscribe") {
            result = {{"torrents", torrent::api::list_to_json(QList<Torrent>{torrent_})}};
        } else if (method == "files") {
            const QList<File> files = {{.path = "x", .size = 1},
                                       {.index = 1, .path = "y", .size = 1}};
            result = {{"files", torrent::api::list_to_json(files)}};
        } else if (method == "rules_status") {
            result = to_json(torrent::api::RulesStatus{true, 0, 0, {}});
        } else if (method == "peers") {
            result = {{"peers", QJsonArray()}};
        } else if (method == "set_wanted_files") {
            last_wanted = request.value("params").toObject();
            if (hold_wanted) {
                return;
            }
        }
        send({{"id", request.value("id")}, {"result", result}});
    }

    QTemporaryDir folder_;
    QLocalServer server_;
    QLocalSocket* socket_ = nullptr;
    Torrent torrent_;
    Settings settings_;
};

bool wait_for(const std::function<bool()>& done) {
    const QDeadlineTimer deadline(5000);
    while (!done() && !deadline.hasExpired()) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return done();
}

} // namespace

TEST_CASE("formats numbers for the list") {
    CHECK(rate_text(0).isEmpty());
    CHECK(rate_text(1536) == "1.5 KiB/s");
    CHECK(percent_text(0.99999) == "99.9%");
    CHECK(percent_text(1) == "100.0%");
    CHECK(duration_text(-1).isEmpty());
    CHECK(duration_text(59) == "59 s");
    CHECK(duration_text(3700) == "1 h 1 min");
    CHECK(duration_text(90000) == "1 d 1 h");
    CHECK(is_magnet("MAGNET:?xt=1"));
    CHECK_FALSE(is_magnet("http://example.com"));
}

TEST_CASE("list updates keep rows in place") {
    TorrentModel model;
    model.set_torrents({make_torrent("a"), make_torrent("b"), make_torrent("c")});
    const QPersistentModelIndex c = model.index(2, 0);
    Torrent changed = make_torrent("c");
    changed.progress = 0.5;

    model.set_torrents({changed, make_torrent("d"), make_torrent("b")});

    REQUIRE(model.rowCount() == 3);
    REQUIRE(c.isValid());
    CHECK(c.data() == "Name of c");
    CHECK(c.data(TorrentModel::progress_role).toDouble() == 0.5);
    CHECK(model.at(2).id == "d");
    CHECK(model.find("a") == nullptr);
}

TEST_CASE("names in the list cannot disguise themselves") {
    TorrentModel model;
    Torrent hostile = make_torrent("a");
    hostile.name = QString("<img src=x>song") + QChar(0x202E) + "3pm.exe";
    model.set_torrents({hostile});
    CHECK(model.index(0, 0).data() == "<img src=x>song?3pm.exe");
    CHECK(model.index(0, 0).data(Qt::ToolTipRole) == "&lt;img src=x&gt;song?3pm.exe");
}

TEST_CASE("sorts sizes as numbers and filters by state and text") {
    TorrentModel model;
    Torrent small = make_torrent("small", State::paused);
    small.total_bytes = 900;
    Torrent large = make_torrent("large");
    large.total_bytes = 5'000'000;
    model.set_torrents({large, small});
    TorrentFilterModel shown(model);

    shown.sort(TorrentModel::size);
    CHECK(shown.index(0, 0).data() == "Name of small");
    shown.set_filter(Filter::paused);
    CHECK(shown.rowCount() == 1);
    shown.set_filter(Filter::all);
    shown.set_search("LARGE");
    REQUIRE(shown.rowCount() == 1);
    CHECK(shown.index(0, 0).data() == "Name of large");
}

TEST_CASE("file tree groups files and reports choices once") {
    FileTree tree(FileTree::Mode::choose);
    tree.set_files({{.path = "dir/a", .size = 1024},
                    {.index = 1, .path = "dir/b", .size = 1024},
                    {.index = 2, .path = "c", .size = 10}});
    QList<QList<int>> reports;
    QObject::connect(&tree, &FileTree::wanted_changed, &tree,
                     [&](const QList<int>& files) { reports << files; });
    REQUIRE(tree.topLevelItemCount() == 2);
    CHECK(tree.topLevelItem(0)->text(1) == "2.0 KiB");

    tree.topLevelItem(0)->setCheckState(0, Qt::Unchecked);
    QApplication::processEvents();

    CHECK(reports == QList<QList<int>>{{2}});
    CHECK(tree.wanted() == QList<int>{2});
    CHECK(tree.wanted_bytes() == 10);
}

TEST_CASE("file tree shows changes made elsewhere without reporting them") {
    FileTree tree(FileTree::Mode::follow);
    QList<File> files = {{.path = "a", .size = 10}, {.index = 1, .path = "b", .size = 10}};
    tree.set_files(files);
    int reports = 0;
    QObject::connect(&tree, &FileTree::wanted_changed, &tree, [&] { ++reports; });
    files[1].wanted = false;
    files[0].done_bytes = 5;
    tree.set_files(files);
    QApplication::processEvents();
    CHECK(tree.wanted() == QList<int>{0});
    CHECK(tree.topLevelItem(0)->text(2) == "50.0%");
    CHECK(reports == 0);
}

TEST_CASE("add dialog lets you choose files from a .torrent file") {
    SampleBackend backend;
    AddDialog dialog(backend, "/tmp/sample.torrent");
    auto* const add = dialog.findChild<QPushButton*>("add");
    CHECK_FALSE(add->isEnabled());
    QApplication::processEvents();
    REQUIRE(add->isEnabled());

    auto* const files = dialog.findChild<FileTree*>();
    files->set_all_wanted(false);
    QApplication::processEvents();
    CHECK_FALSE(add->isEnabled());
    files->topLevelItem(0)->child(0)->setCheckState(0, Qt::Checked);
    QApplication::processEvents();
    CHECK(add->isEnabled());
    CHECK(dialog.request().wanted_files == QList<int>{0, 1});
}

TEST_CASE("add dialog accepts a magnet link before its files are known") {
    SampleBackend backend;
    const AddDialog dialog(backend, magnet);
    CHECK(dialog.findChild<QPushButton*>("add")->isEnabled());
    CHECK(dialog.request().source == magnet);
    CHECK_FALSE(dialog.request().wanted_files.has_value());
}

TEST_CASE("add dialog accepts a web link") {
    SampleBackend backend;
    const QString link = "https://example.com/Open%20Movies.torrent?key=1";
    const AddDialog dialog(backend, link);
    CHECK(dialog.findChild<QPushButton*>("add")->isEnabled());
    CHECK(dialog.findChild<QLabel*>("message")->text().contains("Downloading"));
    CHECK(dialog.request().source == link);
}

TEST_CASE("add dialog explains a source it cannot read") {
    SampleBackend backend;
    const AddDialog dialog(backend, "notes.txt");
    QApplication::processEvents();
    CHECK_FALSE(dialog.findChild<QPushButton*>("add")->isEnabled());
    CHECK(dialog.findChild<QLabel*>("message")->text().contains("not a magnet link"));
}

TEST_CASE("settings dialog returns what was entered") {
    Settings before;
    before.download_folder = "/downloads";
    before.upload_limit = 50'000; // not a whole number of KiB
    const Preferences preferences{{}, Theme::dark, true, false, false};
    const SettingsDialog dialog(before, preferences);
    CHECK(dialog.settings() == before);
    CHECK(dialog.preferences() == preferences);
    dialog.findChild<QCheckBox*>("notify")->setChecked(true);
    CHECK(dialog.preferences().notify);
    dialog.findChild<QSpinBox*>("downloadLimit")->setValue(2000);
    CHECK(dialog.settings().download_limit == 2000 * 1024);
}

TEST_CASE("settings dialog changes the rules") {
    Settings before;
    before.download_folder = "/downloads";
    before.seeding.ratio = 1.234; // more decimals than the box shows
    before.seeding.minutes = 90;
    before.schedule = {{{0, 1}, 60, 120, false, 5000, 0}, {{6}, 0, 1440, true, 0, 0}};
    const SettingsDialog dialog(before, Preferences{});
    CHECK(dialog.settings() == before);

    dialog.findChild<QSpinBox*>("maxDownloads")->setValue(0);
    dialog.findChild<QCheckBox*>("useRatio")->setChecked(false);
    dialog.findChild<QLineEdit*>("watchedFolder")->setText("/watched");
    CHECK(dialog.settings().max_active_downloads == 0);
    CHECK(dialog.settings().seeding == SeedingLimits{{}, 90});
    CHECK(dialog.settings().watched_folder == "/watched");
    auto* const save = dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save);
    CHECK(save->isEnabled());
    dialog.findChild<QLineEdit*>("watchedFolder")->setText("watched");
    CHECK_FALSE(save->isEnabled());

    auto* const list = dialog.findChild<QTreeWidget*>("schedule");
    REQUIRE(list->topLevelItemCount() == 2);
    list->setCurrentItem(list->topLevelItem(1));
    dialog.findChild<QPushButton*>("moveUp")->click();
    CHECK(dialog.settings().schedule == QList{before.schedule[1], before.schedule[0]});
    dialog.findChild<QPushButton*>("removeEntry")->click();
    CHECK(dialog.settings().schedule == QList{before.schedule[0]});
    dialog.findChild<QPushButton*>("addEntry")->click();
    auto* const entry = dialog.findChild<ScheduleEntryDialog*>();
    REQUIRE(entry != nullptr);
    entry->findChild<QRadioButton*>("pause")->setChecked(true);
    entry->accept();
    CHECK(dialog.settings().schedule.last() ==
          ScheduleEntry{{0, 1, 2, 3, 4}, 540, 1020, true, 0, 0});
}

TEST_CASE("schedule entry dialog understands midnight") {
    const ScheduleEntryDialog dialog({{0}, 0, 1440, true, 0, 0});
    auto* const ok = dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
    auto* const note = dialog.findChild<QLabel*>("nextDay");
    CHECK(dialog.entry() == ScheduleEntry{{0}, 0, 1440, true, 0, 0});
    CHECK(note->text() == "The whole day.");
    dialog.findChild<QTimeEdit*>("from")->setTime({23, 0});
    CHECK(dialog.entry().end == 1440);
    CHECK(note->text().isEmpty());
    dialog.findChild<QTimeEdit*>("to")->setTime({6, 30});
    CHECK(dialog.entry().end == 390);
    CHECK(note->text() == "Ends on the next day.");
    dialog.findChild<QTimeEdit*>("to")->setTime({23, 0});
    CHECK_FALSE(ok->isEnabled());
    dialog.findChild<QTimeEdit*>("to")->setTime({23, 30});
    CHECK(ok->isEnabled());
    dialog.findChild<QCheckBox*>("day0")->setChecked(false);
    CHECK_FALSE(ok->isEnabled());
}

TEST_CASE("schedule days are grouped") {
    QLocale::setDefault(QLocale::c());
    CHECK(days_text({0, 1, 2, 3, 4}) == "Mon - Fri");
    CHECK(days_text({6, 5, 0}) == "Mon, Sat, Sun");
    CHECK(days_text({0, 1, 2, 3, 4, 5, 6}) == "Every day");
}

TEST_CASE("window moves a download in the queue") {
    const Fixture f;
    f.select("Open Movies");
    CHECK(f.torrent("Open Movies").queue_position == 0);
    action(f.window, "Move down")->trigger();
    CHECK(f.torrent("Open Movies").queue_position == 1);
    CHECK(f.torrent("ubuntu-24.04.3-desktop-amd64.iso").queue_position == 0);
    action(f.window, "Move to the bottom")->trigger();
    CHECK(f.torrent("Open Movies").queue_position == 4);
    action(f.window, "Move to the top")->trigger();
    CHECK(f.torrent("Open Movies").queue_position == 0);
    action(f.window, "Move up")->trigger();
    CHECK(f.torrent("Open Movies").queue_position == 0);

    f.select("debian-13.2.0-amd64-netinst.iso"); // finished
    CHECK_FALSE(action(f.window, "Queue")->isEnabled());
}

TEST_CASE("window changes the limits of one torrent") {
    Fixture f;
    f.select("Open Movies");
    action(f.window, "Limits")->trigger();
    auto* const dialog = f.window.findChild<LimitsDialog*>();
    REQUIRE(dialog != nullptr);
    CHECK(dialog->limits() == TorrentLimits{});
    dialog->findChild<QSpinBox*>("uploadLimit")->setValue(10);
    dialog->findChild<QCheckBox*>("ownSeeding")->setChecked(true);
    dialog->findChild<QCheckBox*>("useRatio")->setChecked(true);
    dialog->findChild<QDoubleSpinBox*>("ratio")->setValue(0.5);
    dialog->accept();

    TorrentLimits stored;
    QObject::connect(&f.backend, &Backend::limits_received, &f.window,
                     [&](const QString&, const TorrentLimits& limits) { stored = limits; });
    f.backend.ask_limits(f.torrent("Open Movies").id);
    CHECK(stored == TorrentLimits{0, 10 * 1024, SeedingLimits{0.5, {}}});
}

TEST_CASE("window says when the schedule has paused everything") {
    Fixture f;
    auto* const label = f.window.findChild<QLabel*>("rulesStatus");
    CHECK(label->text().isEmpty());
    f.backend.set_rules_status({true, 0, 0, "Could not add x.torrent."});
    CHECK(label->text().contains("paused all transfers"));
    CHECK(label->text().contains("x.torrent"));
    f.backend.set_rules_status({});
    CHECK(label->text().isEmpty());
}

TEST_CASE("window pauses and resumes the selected torrent") {
    const Fixture f;
    f.select("Open Movies");
    CHECK_FALSE(action(f.window, "Resume")->isEnabled());
    action(f.window, "Pause")->trigger();
    CHECK(f.torrent("Open Movies").state == State::paused);
    CHECK_FALSE(action(f.window, "Pause")->isEnabled());
    action(f.window, "Resume")->trigger();
    CHECK(f.torrent("Open Movies").state == State::downloading);
}

TEST_CASE("window shows details and changes wanted files") {
    const Fixture f;
    f.select("Open Movies");
    auto* const details = f.window.findChild<DetailsPanel*>();
    CHECK(details->findChild<QLabel*>("detailName")->text() == "Open Movies");
    auto* const files = details->findChild<FileTree*>();
    REQUIRE(files->file_count() == 6);
    files->topLevelItem(0)->child(2)->setCheckState(0, Qt::Unchecked);
    QApplication::processEvents();
    CHECK_FALSE(f.backend.files(f.torrent("Open Movies").id).at(4).wanted);
}

TEST_CASE("window asks before it removes, and keeps files by default") {
    const Fixture f;
    f.select("Open Movies");
    action(f.window, "Remove")->trigger();
    auto* const box = f.window.findChild<QMessageBox*>("removeBox");
    REQUIRE(box != nullptr);
    CHECK_FALSE(box->checkBox()->isChecked());
    CHECK(f.backend.torrents().size() == 6);
    const auto buttons = box->buttons();
    const auto remove = std::find_if(buttons.begin(), buttons.end(), [&](QAbstractButton* button) {
        return box->buttonRole(button) == QMessageBox::AcceptRole;
    });
    (*remove)->click();
    CHECK(f.backend.torrents().size() == 5);
}

TEST_CASE("window adds a torrent from the dialog") {
    Fixture f;
    f.window.open_add_dialog(magnet);
    f.window.findChild<AddDialog*>()->accept();
    CHECK(f.torrent("Sample").state == State::downloading);
    CHECK(f.list->model()->rowCount() == 7);
}

TEST_CASE("window says when nothing matches and when it is not connected") {
    Fixture f;
    auto* const title = f.window.findChild<QLabel*>("emptyState");
    CHECK_FALSE(title->isVisible());
    f.window.findChild<QLineEdit*>("search")->setText("no such name");
    CHECK(title->isVisible());
    CHECK(title->text() == "Nothing to show");
    f.backend.set_connected(false);
    CHECK(title->text() == "Not connected");
    CHECK_FALSE(action(f.window, "Add")->isEnabled());
}

TEST_CASE("window follows the background service") {
    FakeService service;
    ServiceBackend backend(service.options(), nullptr);
    MainWindow window(backend);
    window.show();
    backend.start();
    auto* const list = window.findChild<QTreeView*>("torrents");
    REQUIRE(wait_for([&] { return list->model()->rowCount() == 1; }));
    CHECK(backend.settings().download_folder == "/downloads");
    CHECK(wait_for([&] { return backend.rules_status().paused; }));

    SECTION("shows files, and keeps a choice until the service has saved it") {
        list->setCurrentIndex(list->model()->index(0, 0));
        auto* const files = window.findChild<DetailsPanel*>()->findChild<FileTree*>();
        REQUIRE(wait_for([&] { return files->file_count() == 2; }));
        service.hold_wanted = true;
        files->topLevelItem(0)->setCheckState(0, Qt::Unchecked);
        REQUIRE(wait_for([&] { return !service.last_wanted.isEmpty(); }));
        CHECK(service.last_wanted.value("wanted_files").toArray() == QJsonArray{1});
        // The next list still has the old choice, and must not undo the new one.
        const QDeadlineTimer later(1500);
        wait_for([&] { return later.hasExpired(); });
        CHECK(files->wanted() == QList<int>{1});
    }
    SECTION("removes a torrent that was removed elsewhere") {
        service.send(
            {{"event", "torrents_removed"}, {"data", QJsonObject{{"ids", QJsonArray{"a"}}}}});
        CHECK(wait_for([&] { return list->model()->rowCount() == 0; }));
    }
    SECTION("explains an action that failed") {
        QString message;
        QObject::connect(&backend, &Backend::failed, &window,
                         [&](const QString& text) { message = text; });
        service.refuse = "pause";
        backend.pause({"a"});
        CHECK(wait_for([&] { return message == "Refused."; }));
    }
    SECTION("can reconnect after losing the service") {
        service.drop();
        REQUIRE(wait_for([&] { return !backend.is_connected(); }));
        CHECK(list->model()->rowCount() == 0);
        CHECK(window.findChild<QLabel*>("emptyState")->text() == "Not connected");
        backend.start();
        CHECK(wait_for([&] { return list->model()->rowCount() == 1; }));
    }
}

namespace {

// How far apart two colors are, from 1 to 21, as the web accessibility guidelines count it.
double contrast(const QColor& first, const QColor& second) {
    const auto light = [](const QColor& color) {
        const auto part = [](double value) {
            return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * part(color.redF()) + 0.7152 * part(color.greenF()) +
               0.0722 * part(color.blueF()) + 0.05;
    };
    const auto [low, high] = std::minmax({light(first), light(second)});
    return high / low;
}

void check_dark_colors(const QPalette& general, const QPalette& fields) {
    const QColor group_box(0x3F, 0x3F, 0x3F); // the lightest place that has a help text
    CHECK(contrast(general.color(QPalette::PlaceholderText), group_box) >= 4.5);
    CHECK(contrast(fields.color(QPalette::PlaceholderText), fields.color(QPalette::Base)) >= 4.5);
    for (const auto group : {QPalette::Active, QPalette::Inactive}) {
        CHECK(contrast(general.color(group, QPalette::WindowText), group_box) >= 7);
        CHECK(contrast(general.color(group, QPalette::Text),
                       general.color(group, QPalette::Base)) >= 7);
        CHECK(contrast(fields.color(group, QPalette::Text), fields.color(group, QPalette::Base)) >=
              7);
        CHECK(contrast(general.color(group, QPalette::Highlight),
                       general.color(group, QPalette::Base)) >= 1.5);
    }
    CHECK(contrast(general.color(QPalette::Disabled, QPalette::WindowText),
                   general.color(QPalette::Window)) >= 3);
}

} // namespace

TEST_CASE("The dark colors for macOS are easy to read") {
    QPalette system;
    system.setColor(QPalette::Active, QPalette::Highlight, QColor(0x00, 0x59, 0xD1));
    const DarkColors colors = dark_colors(system);
    check_dark_colors(colors.general, colors.fields);
}

#ifdef Q_OS_MACOS
// Hidden, because it needs the real windows of macOS. CMakeLists.txt runs it with those.
TEST_CASE("The theme changes the colors on macOS, and back", "[.macos]") {
    // macOS changes the theme a moment after it is asked to.
    const auto change_to = [](Theme theme, Qt::ColorScheme scheme) {
        apply_theme(theme);
        REQUIRE(wait_for([&] { return QGuiApplication::styleHints()->colorScheme() == scheme; }));
    };
    change_to(Theme::light, Qt::ColorScheme::Light);
    const QPalette light = QApplication::palette();
    const QPalette light_list = QApplication::palette("QAbstractItemView");
    CHECK(light.color(QPalette::Window).lightness() > 200);

    change_to(Theme::dark, Qt::ColorScheme::Dark);
    check_dark_colors(QApplication::palette(), QApplication::palette("QLineEdit"));
    CHECK(QApplication::palette("QAbstractSpinBox") == QApplication::palette("QLineEdit"));

    change_to(Theme::light, Qt::ColorScheme::Light);
    CHECK(QApplication::palette() == light);
    CHECK(QApplication::palette("QAbstractItemView") == light_list);
    apply_theme(Theme::system);
}
#endif
