#include "gui/problem_text.h"

#include "gui/format.h"

#include <QCoreApplication>
#include <QRegularExpression>

namespace torrent::gui {

namespace {

constexpr auto context = "Problem";

// Lists the messages of the engine and the service for the translation tools. The %1 stands for
// a second message or the number of an error.
// NOLINTBEGIN(bugprone-suspicious-missing-comma): some are too long for one line.
[[maybe_unused]] constexpr const char* messages[] = {
    QT_TRANSLATE_NOOP("Problem", "There is no such file."),
    QT_TRANSLATE_NOOP("Problem", "Could not read the file."),
    QT_TRANSLATE_NOOP("Problem", "Could not read the file: %1"),
    QT_TRANSLATE_NOOP("Problem", "The file is too large to be a .torrent file."),
    QT_TRANSLATE_NOOP("Problem", "The magnet link is not valid: %1"),
    QT_TRANSLATE_NOOP("Problem", "The web link is not valid."),
    QT_TRANSLATE_NOOP("Problem", "The file behind this link is too large to be a .torrent file."),
    QT_TRANSLATE_NOOP("Problem", "The website refused access (error %1). If you need to sign in "
                                 "there, download the .torrent file in your browser."),
    QT_TRANSLATE_NOOP("Problem", "The website answered with error %1."),
    QT_TRANSLATE_NOOP("Problem", "The website took too long to answer."),
    QT_TRANSLATE_NOOP("Problem", "Could not download the .torrent file: %1"),
    QT_TRANSLATE_NOOP("Problem", "This link does not lead to a .torrent file. Open it in your "
                                 "browser and download the file there."),
    QT_TRANSLATE_NOOP("Problem", "The website forwards this link too many times."),
    QT_TRANSLATE_NOOP("Problem",
                      "The website forwards this link to an address that is not secure."),
    QT_TRANSLATE_NOOP("Problem", "The .torrent file is not valid: %1"),
    QT_TRANSLATE_NOOP("Problem", "The files of this torrent are not known yet."),
    QT_TRANSLATE_NOOP("Problem", "Choose at least one file."),
    QT_TRANSLATE_NOOP("Problem", "There is no such torrent."),
    QT_TRANSLATE_NOOP("Problem", "Could not create the download folder: %1"),
    QT_TRANSLATE_NOOP("Problem", "This torrent is already in the list."),
    QT_TRANSLATE_NOOP("Problem",
                      "The files of this torrent are still being deleted. Try again soon."),
    QT_TRANSLATE_NOOP("Problem", "Could not add the torrent: %1"),
    QT_TRANSLATE_NOOP("Problem", "Could not add %1. %2"),
    QT_TRANSLATE_NOOP("Problem", "Could not open the magnet link: %1"),
    QT_TRANSLATE_NOOP(
        "Problem", "The download folder is missing. Connect its drive or create it, then resume."),
    QT_TRANSLATE_NOOP("Problem", "Could not read the watched folder: %1"),
    QT_TRANSLATE_NOOP("Problem", "The download folder has to be a full path."),
    QT_TRANSLATE_NOOP("Problem", "The watched folder has to be a full path."),
    QT_TRANSLATE_NOOP("Problem", "The folder has to be a full path."),
    QT_TRANSLATE_NOOP("Problem", "The torrent was removed."),
    QT_TRANSLATE_NOOP("Problem", "The background service is stopping."),
    QT_TRANSLATE_NOOP("Problem",
                      "This program and the background service are of different versions."),
    QT_TRANSLATE_NOOP("Problem", "Removed from the list, but some files could not be deleted: %1"),
    QT_TRANSLATE_NOOP("Problem", "some files are still there"),
    // The most likely problems with a disk, as macOS and Linux describe them.
    QT_TRANSLATE_NOOP("Problem", "No space left on device"),
    QT_TRANSLATE_NOOP("Problem", "Permission denied"),
    QT_TRANSLATE_NOOP("Problem", "No such file or directory"),
    QT_TRANSLATE_NOOP("Problem", "Read-only file system"),
    QT_TRANSLATE_NOOP("Problem", "Input/output error"),
    // From the sample torrents.
    QT_TRANSLATE_NOOP("Problem", "The disk is full."),
};
// NOLINTEND(bugprone-suspicious-missing-comma)

QString translate(const QString& message) {
    return QCoreApplication::translate(context, message.toUtf8().constData());
}

QString translate_all(const QString& message) {
    static const QRegularExpression watched(
        QRegularExpression::anchoredPattern("Could not add (.+\\.torrent)\\. (.+)"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    if (const auto match = watched.match(message); match.hasMatch()) {
        return QCoreApplication::translate(context, "Could not add %1. %2")
            .arg(match.captured(1), translate_all(match.captured(2)));
    }
    if (const qsizetype colon = message.indexOf(": "); colon >= 0) {
        const QString pattern = message.left(colon) + ": %1";
        if (const QString translated = translate(pattern); translated != pattern) {
            return translated.arg(translate_all(message.mid(colon + 2)));
        }
    }
    // The number that a website answered with.
    static const QRegularExpression code("error ([0-9]+)");
    if (const auto match = code.match(message); match.hasMatch()) {
        QString pattern = message;
        pattern.replace(match.capturedStart(1), match.capturedLength(1), "%1");
        if (const QString translated = translate(pattern); translated != pattern) {
            return translated.arg(match.captured(1));
        }
    }
    return translate(message);
}

} // namespace

QString problem_text(const QString& message) {
    return display_text(translate_all(message));
}

} // namespace torrent::gui
