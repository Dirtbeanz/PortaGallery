#include "mainwindow.h"

#include <QChar>
#include <QLabel>

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("PortaGallery"));
    resize(1100, 750);

    auto *label = new QLabel(QStringLiteral("PortaGallery\nNative Linux app"), this);
    label->setAlignment(Qt::AlignCenter);
    setCentralWidget(label);
}
