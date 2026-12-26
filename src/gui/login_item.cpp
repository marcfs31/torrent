#include "gui/login_item.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

#include <tuple>
#include <utility>

namespace torrent::gui {

namespace {

#ifdef Q_OS_WIN
const QString value_name = QStringLiteral("Torrent");

QString note_for(const QString& program) {
    return "\"" + QDir::toNativeSeparators(program) + "\" --hidden";
}
#else

#ifdef Q_OS_MACOS
const QString file_name = QStringLiteral("/io.github.marcfs31.torrent.plist");

QString default_location() {
    return QDir::homePath() + "/Library/LaunchAgents";
}

QString note_for(const QString& program) {
    // The background service has to go on when the app quits, hence AbandonProcessGroup.
    return QStringLiteral(R"(<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>Label</key>
    <string>io.github.marcfs31.torrent</string>
    <key>ProgramArguments</key>
    <array>
        <string>%1</string>
        <string>--hidden</string>
    </array>
    <key>RunAtLoad</key>
    <true/>
    <key>ProcessType</key>
    <string>Interactive</string>
    <key>AbandonProcessGroup</key>
    <true/>
</dict>
</plist>
)")
        .arg(program.toHtmlEscaped());
}
#else
const QString file_name = QStringLiteral("/torrent-desktop.desktop");

QString default_location() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/autostart";
}

QString note_for(const QString& program) {
    // The desktop entry format reads the value twice, first as a string and then as a command.
    QString quoted;
    for (const QChar c : program) {
        if (c == '\\') {
            quoted += R"(\\\\)";
        } else if (c == '"' || c == '`' || c == '$') {
            quoted += R"(\\)" + QString(c);
        } else if (c == '%') {
            quoted += "%%";
        } else {
            quoted += c;
        }
    }
    return QStringLiteral("[Desktop Entry]\n"
                          "Type=Application\n"
                          "Name=Fors Torrent\n"
                          "Exec=\"") +
           quoted + "\" --hidden\nTerminal=false\n";
}
#endif

QByteArray read_note(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
#endif

} // namespace

QString program_to_start() {
    QString program = QCoreApplication::applicationFilePath();
#ifdef Q_OS_LINUX
    // Programs that another AppImage starts have these too, hence the check of the folder.
    QString image = qEnvironmentVariable("APPIMAGE");
    const QString folder = qEnvironmentVariable("APPDIR");
    if (!image.isEmpty() && !folder.isEmpty() && program.startsWith(folder + "/")) {
        return image;
    }
#endif
    return program;
}

#ifdef Q_OS_WIN
LoginItem::LoginItem()
    : LoginItem("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                program_to_start()) {}
#else
LoginItem::LoginItem() : LoginItem(default_location(), program_to_start()) {}
#endif

LoginItem::LoginItem(QString location, QString program)
    : location_(std::move(location)), program_(std::move(program)) {}

#ifdef Q_OS_WIN

bool LoginItem::is_enabled() const {
    return QSettings(location_, QSettings::NativeFormat).contains(value_name);
}

bool LoginItem::set_enabled(bool enabled) {
    QSettings registry(location_, QSettings::NativeFormat);
    if (enabled) {
        registry.setValue(value_name, note_for(program_));
    } else {
        registry.remove(value_name);
    }
    registry.sync();
    return registry.status() == QSettings::NoError;
}

void LoginItem::refresh() {
    if (is_enabled() && QSettings(location_, QSettings::NativeFormat).value(value_name) !=
                            QVariant(note_for(program_))) {
        std::ignore = set_enabled(true);
    }
}

#else

bool LoginItem::is_enabled() const {
    const QByteArray note = read_note(location_ + file_name);
    // Some Linux desktops turn an entry off with one of these lines instead of deleting it.
    return !note.isEmpty() && !note.contains("\nHidden=true") &&
           !note.contains("\nX-GNOME-Autostart-enabled=false");
}

bool LoginItem::set_enabled(bool enabled) {
    const QString path = location_ + file_name;
    if (!enabled) {
        return !QFile::exists(path) || QFile::remove(path);
    }
    QSaveFile file(path);
    return QDir().mkpath(location_) && file.open(QIODevice::WriteOnly) &&
           file.write(note_for(program_).toUtf8()) > 0 && file.commit();
}

void LoginItem::refresh() {
    if (is_enabled() && read_note(location_ + file_name) != note_for(program_).toUtf8()) {
        std::ignore = set_enabled(true);
    }
}

#endif

} // namespace torrent::gui
