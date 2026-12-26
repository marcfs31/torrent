#include "gui/details_panel.h"
#include "gui/format.h"
#include "gui/language.h"
#include "gui/main_window.h"
#include "gui/preferences.h"
#include "gui/problem_text.h"
#include "gui/sample_backend.h"
#include "gui/settings_dialog.h"

#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QTreeView>

using namespace torrent::gui;

namespace {

// Uses a language for one test, and then goes back to the one of the other tests.
struct UseLanguage {
    explicit UseLanguage(const QString& code) { apply_language(code); }
    ~UseLanguage() { apply_language("en"); }
    UseLanguage(const UseLanguage&) = delete;
    UseLanguage& operator=(const UseLanguage&) = delete;
};

QString cancel_text() {
    const QDialogButtonBox buttons(QDialogButtonBox::Cancel);
    return buttons.button(QDialogButtonBox::Cancel)->text().remove('&');
}

} // namespace

TEST_CASE("an open window changes its language") {
    SampleBackend backend;
    MainWindow window(backend);
    backend.set_connected(true);
    window.show();
    const auto* const filters = window.findChild<QListWidget*>("filters");
    const auto* const search = window.findChild<QLineEdit*>("search");
    const auto* const list = window.findChild<QTreeView*>("torrents");
    const auto* const details = window.findChild<DetailsPanel*>();
    const auto status = [&] { return list->model()->headerData(3, Qt::Horizontal).toString(); };
    REQUIRE(search->placeholderText() == "Search");

    {
        const UseLanguage spanish("es");
        QApplication::processEvents();
        CHECK(search->placeholderText() == "Buscar");
        CHECK(filters->item(0)->text() == "Todos (6)");
        CHECK(status() == "Estado");
        CHECK(details->tabText(1) == "Archivos");
        CHECK(details->findChild<QLabel*>("detailName")->text() ==
              "Selecciona un torrent para ver sus detalles.");
        CHECK(cancel_text() == "Cancelar");
        apply_language("ca");
        QApplication::processEvents();
        CHECK(search->placeholderText() == "Cerca");
        CHECK(filters->item(0)->text() == "Tots (6)");
        CHECK(status() == "Estat");
        CHECK(details->tabText(1) == "Fitxers");
        CHECK(cancel_text().startsWith("Cancel"));
        CHECK(cancel_text() != "Cancel");
    }
    QApplication::processEvents();
    CHECK(search->placeholderText() == "Search");
    CHECK(filters->item(0)->text() == "All (6)");
    CHECK(status() == "Status");
    CHECK(cancel_text() == "Cancel");
}

TEST_CASE("numbers follow the language") {
    // Not Spanish, because the country of the system decides there: a decimal point in the United
    // States, a comma in Spain.
    const UseLanguage catalan("ca");
    CHECK(size_text(1536) == "1,5 KiB");
    CHECK(percent_text(0.5) == "50,0 %");
}

TEST_CASE("problems from the service are translated as far as they are known") {
    CHECK(problem_text("Could not read the file: Permission denied") ==
          "Could not read the file: Permission denied");
    const UseLanguage spanish("es");
    CHECK(problem_text("There is no such torrent.") == "Ese torrent no existe.");
    CHECK(problem_text("Could not read the file: Permission denied") ==
          "No se ha podido leer el archivo: Permiso denegado");
    CHECK(problem_text("Could not read the file: something %1 new") ==
          "No se ha podido leer el archivo: something %1 new");
    CHECK(problem_text("Could not add a. %2: b.torrent. The .torrent file is not valid: odd") ==
          "No se ha podido añadir a. %2: b.torrent. El archivo .torrent no es válido: odd");
    CHECK(problem_text("The website answered with error 404.") ==
          "El sitio web ha respondido con el error 404.");
    CHECK(problem_text("Something new.") == "Something new.");
    CHECK(problem_text("").isEmpty());
}

TEST_CASE("the language is kept, and an unknown one means the one of the system") {
    CHECK(load_preferences().language.isEmpty());
    Preferences preferences;
    preferences.language = "ca";
    const SettingsDialog dialog({}, preferences);
    CHECK(dialog.findChild<QComboBox*>("language")->currentText() == "Català");
    CHECK(dialog.preferences().language == "ca");
    save_language("ca");
    CHECK(load_preferences().language == "ca");
    save_language("xx");
    CHECK(saved_language().isEmpty());
    save_language({});
}
