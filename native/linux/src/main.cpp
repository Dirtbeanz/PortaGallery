#include "apppaths.h"
#include "configstore.h"
#include "mainwindow.h"
#include "theme.h"

#include <QApplication>
#include <clocale>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("PortaGallery"));
    QApplication::setOrganizationName(QStringLiteral("com.photoalbum.photo_gallery"));
    QApplication::setDesktopFileName(QStringLiteral("portagallery"));
    // libmpv requires LC_NUMERIC=C; Qt sets the locale from the environment.
    std::setlocale(LC_NUMERIC, "C");
    ConfigStore config(AppPaths::configFile());
    config.load();
    Theme::apply(app, Theme::modeFromKey(config.theme), Theme::accentFromKey(config.accentColor));

    MainWindow window;
    window.show();
    return app.exec();
}
