#pragma once

#include <QString>

#include <functional>
#include <span>

class QWidget;

namespace torrent::gui {

struct Language {
    const char* code; // as in QLocale, and in the names of the translation files
    const char* name; // in the language itself
};

std::span<const Language> languages();

// The code of the chosen language, or an empty text to follow the system.
QString saved_language();
void save_language(const QString& code);

// Shows the app in this language from now on. An empty code stands for the first language of the
// system that the app has, or English.
void apply_language(const QString& code);

// Sets texts now, and again whenever the language changes. Only needed for windows that stay:
// a dialog gets the current language when it opens.
void keep_translated(QWidget& widget, std::function<void()> set_texts);

} // namespace torrent::gui
