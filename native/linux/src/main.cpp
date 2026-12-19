#include "mainwindow.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("PortaGallery"));
    QApplication::setOrganizationName(QStringLiteral("com.photoalbum.photo_gallery"));

    MainWindow window;
    window.show();
    return app.exec();
}
