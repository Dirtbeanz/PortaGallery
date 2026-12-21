#include "configstore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>

ConfigStore::ConfigStore(const QString &configFile) : m_file(configFile) {}

QJsonObject ConfigStore::loadMap() const
{
    QFile file(m_file);
    if (!file.exists() || !file.open(QIODevice::ReadOnly))
        return {};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    return doc.isObject() ? doc.object() : QJsonObject();
}

bool ConfigStore::saveMap(const QJsonObject &map)
{
    const QDir dir = QFileInfo(m_file).absoluteDir();
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        lastError = QStringLiteral("Could not create the data folder.");
        return false;
    }
    QSaveFile file(m_file);
    if (!file.open(QIODevice::WriteOnly)) {
        lastError = file.errorString();
        return false;
    }
    file.write(QJsonDocument(map).toJson(QJsonDocument::Compact));
    if (!file.commit()) {
        lastError = file.errorString();
        return false;
    }
    lastError.clear();
    return true;
}

void ConfigStore::load()
{
    const QJsonObject map = loadMap();
    const QJsonValue pathValue = map.value(QStringLiteral("libraryPath"));
    libraryPath = pathValue.isString() ? pathValue.toString() : QString();
    isConfigured = !libraryPath.trimmed().isEmpty() && QDir(libraryPath).exists();
    showHiddenFolders = map.value(QStringLiteral("showHiddenFolders")).toBool(false);
    const QString themeValue = map.value(QStringLiteral("theme")).toString();
    theme = themeValue.isEmpty() ? QStringLiteral("system") : themeValue;
    const QString accentValue = map.value(QStringLiteral("accentColor")).toString();
    accentColor = accentValue.isEmpty() ? QStringLiteral("blue") : accentValue;
}

bool ConfigStore::saveLibraryPath(const QString &path)
{
    libraryPath = path;
    isConfigured = !path.isEmpty() && QDir(path).exists();
    QJsonObject map = loadMap();
    map.insert(QStringLiteral("libraryPath"), path);
    return saveMap(map);
}

bool ConfigStore::saveShowHiddenFolders(bool value)
{
    showHiddenFolders = value;
    QJsonObject map = loadMap();
    map.insert(QStringLiteral("showHiddenFolders"), value);
    return saveMap(map);
}

bool ConfigStore::saveTheme(const QString &value)
{
    theme = value;
    QJsonObject map = loadMap();
    map.insert(QStringLiteral("theme"), value);
    return saveMap(map);
}

bool ConfigStore::saveAccentColor(const QString &value)
{
    accentColor = value;
    QJsonObject map = loadMap();
    map.insert(QStringLiteral("accentColor"), value);
    return saveMap(map);
}
