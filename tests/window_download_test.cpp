#include "gui/add_dialog.h"
#include "gui/details_panel.h"
#include "gui/file_tree.h"
#include "gui/main_window.h"
#include "gui/service_backend.h"
#include "protocol/json.h"
#include "seeder.h"
#include "service/database.h"

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QDeadlineTimer>
#include <QJsonDocument>
#include <QTreeView>

#include <functional>

using namespace torrent::gui;

namespace {

bool wait_for(const std::function<bool()>& done) {
    const QDeadlineTimer deadline(40'000);
    while (!done() && !deadline.hasExpired()) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return done();
}

// Stops the service even when a check fails, so that its folder can be deleted.
class ServiceStopper {
public:
    explicit ServiceStopper(QString folder) : folder_(std::move(folder)) {}
    ~ServiceStopper() {
        torrent::Client client({.start_service = false, .data_folder = folder_}, nullptr);
        bool stopped = false;
        QObject::connect(&client, &torrent::Client::connected, &client,
                         [&] { client.shut_down(&client, [&](const auto&) { stopped = true; }); });
        QObject::connect(&client, &torrent::Client::disconnected, &client, [&] { stopped = true; });
        client.open();
        wait_for([&] { return stopped; });
    }
    ServiceStopper(const ServiceStopper&) = delete;
    ServiceStopper& operator=(const ServiceStopper&) = delete;

private:
    QString folder_;
};

} // namespace

TEST_CASE("window downloads only the chosen file with the real service") {
    const std::string content = sample_data(300'000);
    const Seeder seeder(Files{{"keep.bin", content}, {"skip.bin", sample_data(300'000)}});

    const TempFolder folder;
    const auto downloads = folder.path() / "downloads";
    const QString data_folder = QString::fromStdString(utf8(folder.path()));
    {
        torrent::Database database(utf8(folder.path() / "torrents.db"));
        Settings settings;
        settings.download_folder = QString::fromStdString(utf8(downloads));
        settings.listen_port = 0;
        settings.discovery = false;
        database.store_setting(
            "general", QJsonDocument(torrent::api::to_json(settings)).toJson().toStdString());
    }
    const ServiceStopper stopper(data_folder);

    ServiceBackend backend({.data_folder = data_folder}, nullptr);
    MainWindow window(backend);
    window.show();
    backend.start();
    REQUIRE(wait_for([&] { return backend.is_connected(); }));

    // The link names the peer, because the tests never look for peers on the internet.
    window.open_add_dialog(QString::fromStdString(seeder.magnet() + "&x.pe=" + seeder.address()));
    auto* const dialog = window.findChild<AddDialog*>();
    auto* const choices = dialog->findChild<FileTree*>();
    REQUIRE(wait_for([&] { return choices->file_count() == 2; }));
    REQUIRE(choices->topLevelItemCount() == 1);
    auto* const top = choices->topLevelItem(0);
    for (int i = 0; i < top->childCount(); ++i) {
        if (top->child(i)->text(0) == "skip.bin") {
            top->child(i)->setCheckState(0, Qt::Unchecked);
        }
    }
    dialog->accept();

    auto* const list = window.findChild<QTreeView*>("torrents");
    REQUIRE(wait_for([&] { return list->model()->rowCount() == 1; }));
    list->setCurrentIndex(list->model()->index(0, 0));
    REQUIRE(wait_for([&] {
        return list->model()->index(0, TorrentModel::state).data().toString() == "Seeding";
    }));
    CHECK(read_file(downloads / "sample" / "keep.bin") == content);

    auto* const files = window.findChild<DetailsPanel*>()->findChild<FileTree*>();
    REQUIRE(wait_for([&] { return files->file_count() == 2; }));
    CHECK(files->wanted().size() == 1);
}
