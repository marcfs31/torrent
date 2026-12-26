#pragma once

#include <QJsonObject>
#include <QLocalServer>
#include <QLockFile>
#include <QObject>
#include <QStringList>

namespace torrent::gui {

// Lets one copy of the desktop app run for each data folder. A second copy passes on what it was
// asked to do.
class SingleInstance : public QObject {
    Q_OBJECT

public:
    enum class Outcome {
        first,       // this copy should run, and now listens to later ones
        handed_over, // the copy that already runs took over
        failed,      // another copy runs, but does not answer
    };

    explicit SingleInstance(QString data_folder, QObject* parent = nullptr);

    // Magnet links and full paths, or none to only show the window. Can take some seconds while
    // another copy starts or stops.
    Outcome open(const QStringList& sources);
    // Asks the copy that runs to quit, and waits until it is gone. Outcome::first means that
    // there was none.
    Outcome quit_other();
    // Later copies wait until this one is gone, instead of handing over.
    void stop_listening();

signals:
    void opened(const QStringList& sources);
    void quit_requested();

private:
    Outcome start(const QJsonObject& message);
    void listen();
    void accept();

    QString data_folder_;
    QLockFile lock_;
    QLocalServer server_;
};

} // namespace torrent::gui
