#include "appconfig.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

QString appDataDir() {
    const QByteArray xdg = qgetenv("XDG_DATA_HOME").trimmed();
    const QString base =
        xdg.isEmpty()
            ? QDir::homePath() + QStringLiteral("/.local/share")
            : QString::fromLocal8Bit(xdg);
    const QString dir = QDir::cleanPath(
        QDir(base).filePath(QStringLiteral("com.photoalbum.photo_gallery")));
    QDir().mkpath(dir);
    return dir;
}

AppConfig loadConfig(const QString &dataDir) {
    AppConfig config;
    QFile file(QDir(dataDir).filePath(QStringLiteral("config.json")));
    if (!file.open(QIODevice::ReadOnly)) return config;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) return config;
    const QJsonObject obj = doc.object();
    config.libraryPath = obj.value(QStringLiteral("libraryPath")).toString();
    config.showHiddenFolders =
        obj.value(QStringLiteral("showHiddenFolders")).toBool(false);
    return config;
}

bool saveConfig(const QString &dataDir, const AppConfig &config,
                QString *errorOut) {
    if (!QDir().mkpath(dataDir)) {
        if (errorOut) *errorOut = QStringLiteral("Could not create data folder");
        return false;
    }
    QJsonObject obj;
    obj.insert(QStringLiteral("libraryPath"), config.libraryPath);
    obj.insert(QStringLiteral("showHiddenFolders"), config.showHiddenFolders);

    QSaveFile file(QDir(dataDir).filePath(QStringLiteral("config.json")));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut) *errorOut = file.errorString();
        return false;
    }
    file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (errorOut) *errorOut = file.errorString();
        return false;
    }
    return true;
}
