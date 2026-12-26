#include "gui/language.h"

#include <QCoreApplication>
#include <QEvent>
#include <QLocale>
#include <QSettings>
#include <QTranslator>
#include <QWidget>

#include <algorithm>
#include <array>
#include <utility>

namespace torrent::gui {

namespace {

constexpr auto language_key = "language";
constexpr std::array all_languages = {Language{"en", "English"}, Language{"es", "Español"},
                                      Language{"ca", "Català"}};

bool is_known(const QString& code) {
    return std::any_of(all_languages.begin(), all_languages.end(), [&](const Language& language) {
        return code == QLatin1String(language.code);
    });
}

QString system_language() {
    for (const QString& name : QLocale::system().uiLanguages()) {
        const QString code = name.section('-', 0, 0); // without the script and the country
        if (is_known(code)) {
            return code;
        }
    }
    return "en";
}

// Calls a function when its widget is told about a new language.
class LanguageWatcher : public QObject {
public:
    LanguageWatcher(QWidget& widget, std::function<void()> changed)
        : QObject(&widget), changed_(std::move(changed)) {
        widget.installEventFilter(this);
    }

    bool eventFilter(QObject* watched, QEvent* event) override {
        if (watched == parent() && event->type() == QEvent::LanguageChange) {
            changed_();
        }
        return false;
    }

private:
    std::function<void()> changed_;
};

} // namespace

std::span<const Language> languages() {
    return all_languages;
}

QString saved_language() {
    const QString code = QSettings().value(language_key).toString();
    return is_known(code) ? code : QString();
}

void save_language(const QString& code) {
    QSettings().setValue(language_key, code);
}

void apply_language(const QString& code) {
    const QString language = is_known(code) ? code : system_language();
    // Dates and numbers keep the format of the system's country where they can.
    const QLocale system = QLocale::system();
    const QLocale::Language wanted = QLocale(language).language();
    QLocale::setDefault(system.language() == wanted ? system : QLocale(wanted, system.territory()));

    // The app's own texts, and those that Qt puts on standard buttons. English needs neither.
    for (const QString& name : {QStringLiteral("app"), QStringLiteral("qtbase")}) {
        delete qApp->findChild<QTranslator*>(name);
        auto* const translator = new QTranslator(qApp);
        translator->setObjectName(name);
        if (translator->load(QStringLiteral(":/translations/%1_%2.qm").arg(name, language))) {
            QCoreApplication::installTranslator(translator);
        } else {
            delete translator;
        }
    }
}

void keep_translated(QWidget& widget, std::function<void()> set_texts) {
    set_texts();
    new LanguageWatcher(widget, std::move(set_texts));
}

} // namespace torrent::gui
