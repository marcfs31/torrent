#pragma once

#include <QMainWindow>

namespace torrent {

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);

private:
    void show_about();
};

} // namespace torrent
