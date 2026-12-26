#include "protocol/location.h"
#include "service/service.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QLocalSocket>
#include <QLockFile>

#include <cstdio>
#include <exception>
#include <mutex>

#ifndef Q_OS_WIN
#include <QSocketNotifier>

#include <csignal>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace {

// Holds the messages of this run only, so it stays small.
QFile& log_file() {
    static QFile file;
    return file;
}

void write_log(QtMsgType /*type*/, const QMessageLogContext& /*context*/, const QString& message) {
    static std::mutex mutex;
    const std::lock_guard lock(mutex);
    const QByteArray line =
        QDateTime::currentDateTime().toString(Qt::ISODate).toUtf8() + " " + message.toUtf8() + "\n";
    std::fputs(line.constData(), stderr);
    if (log_file().isOpen()) {
        log_file().write(line);
        log_file().flush();
    }
}

bool answers(const QString& data_folder) {
    QLocalSocket socket;
    socket.connectToServer(torrent::socket_name(data_folder));
    return socket.waitForConnected(1000);
}

enum class Lock { taken, other_service, stuck };

// Waits for a service that is just stopping, but not for one that is there to stay.
Lock take_lock(QLockFile& lock, const QString& data_folder) {
    lock.setStaleLockTime(0); // only stale when its process is gone
    QElapsedTimer waited;
    waited.start();
    while (waited.elapsed() < 15'000) {
        if (lock.tryLock(200)) {
            return Lock::taken;
        }
        if (lock.error() != QLockFile::LockFailedError) {
            return Lock::stuck;
        }
        if (answers(data_folder)) {
            return Lock::other_service;
        }
    }
    return Lock::stuck;
}

#ifndef Q_OS_WIN
int signal_pipe[2] = {-1, -1};

extern "C" void on_signal(int /*signal*/) {
    const char byte = 0;
    // Nothing useful can be done here if it fails.
    [[maybe_unused]] const auto written = write(signal_pipe[1], &byte, 1);
}

// Saves before exiting when the system or the user ends the program.
void stop_on_signals(torrent::Service& service) {
    if (pipe(signal_pipe) != 0) {
        return;
    }
    for (const int end : signal_pipe) {
        fcntl(end, F_SETFD, FD_CLOEXEC);
        fcntl(end, F_SETFL, O_NONBLOCK);
    }
    auto* const notifier = new QSocketNotifier(signal_pipe[0], QSocketNotifier::Read, &service);
    QObject::connect(notifier, &QSocketNotifier::activated, &service, [notifier, &service] {
        notifier->setEnabled(false);
        service.stop();
    });
    for (const int signal : {SIGINT, SIGTERM, SIGHUP}) {
        std::signal(signal, on_signal);
    }
}
#endif

int run(int argc, char** argv) {
    const QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName("torrent-service");
    QCoreApplication::setApplicationVersion(TORRENT_APP_VERSION);

    QCommandLineParser parser;
    parser.setApplicationDescription("Downloads torrents in the background. The torrent command "
                                     "and the desktop app start it when they need it.");
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption folder_option("data-folder", "Where to keep the list of torrents.",
                                           "folder", torrent::data_folder());
    parser.addOption(folder_option);
    parser.process(app);

    const QString folder = QDir::cleanPath(QDir(parser.value(folder_option)).absolutePath());
    if (!torrent::create_data_folder(folder)) {
        qCritical("Could not create the folder %s.", qPrintable(folder));
        return 1;
    }
    QLockFile lock(folder + "/service.lock");
    const Lock result = take_lock(lock, folder);
    if (result == Lock::other_service) {
        qInfo("The service is already running.");
        return 0;
    }
    log_file().setFileName(folder + "/service.log");
    if (result == Lock::taken) {
        if (!log_file().open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            qWarning("Could not write the log.");
        }
        qInstallMessageHandler(write_log);
    } else {
        qCritical("Could not lock the folder %s.", qPrintable(folder));
        return 1;
    }

    try {
        torrent::Service service(folder);
        // Queued, because the loop may not run yet when it stops.
        QObject::connect(&service, &torrent::Service::stopped, &app, &QCoreApplication::quit,
                         Qt::QueuedConnection);
#ifndef Q_OS_WIN
        stop_on_signals(service);
#endif
        if (!service.listen()) {
            return 1;
        }
        qInfo("Started version %s.", TORRENT_APP_VERSION);
        const int code = QCoreApplication::exec();
        qInfo("Stopped.");
        return code;
    } catch (const std::exception& error) {
        qCritical("%s", error.what());
        return 1;
    }
}

} // namespace

int main(int argc, char** argv) {
    return run(argc, argv);
}
