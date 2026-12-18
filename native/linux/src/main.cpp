#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>

#include "appconfig.h"
#include "gallerycontroller.h"
#include "thumbnailprovider.h"

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("Dirtbeanz"));
    app.setApplicationName(QStringLiteral("PortaGallery"));
    app.setApplicationVersion(QStringLiteral("2.0.0"));

    QQuickStyle::setStyle(QStringLiteral("Material"));

    const QString dataDir = appDataDir();
    GalleryController gallery(dataDir);
    ThumbnailProvider thumbnails(
        QDir(dataDir).filePath(QStringLiteral("thumbnails")));

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("gallery"), &gallery);
    engine.rootContext()->setContextProperty(QStringLiteral("thumbnails"),
                                             &thumbnails);
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        []() { QCoreApplication::exit(-1); }, Qt::QueuedConnection);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) return -1;
    return app.exec();
}
