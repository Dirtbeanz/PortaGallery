#pragma once

#include <QJsonObject>
#include <QString>

/**
 * Reads and writes config.json in the app data folder. Keeps unknown keys.
 * See native/docs/native-spec.md, section 3.2.
 */
class ConfigStore {
public:
    explicit ConfigStore(const QString &configFile);

    void load();
    bool saveLibraryPath(const QString &path);
    bool saveShowHiddenFolders(bool value);
    bool saveTheme(const QString &value);
    bool saveAccentColor(const QString &value);
    bool saveAlbumLayout(const QString &value);
    bool saveCollectionLayout(const QString &value);

    /** True when a library path is saved, even if the folder is missing. */
    bool hasLibrary() const { return !libraryPath.trimmed().isEmpty(); }

    QString libraryPath;       ///< Empty when not set.
    bool isConfigured = false; ///< Library path is set and the folder exists.
    bool showHiddenFolders = false;
    QString theme = QStringLiteral("system");
    QString accentColor = QStringLiteral("blue");
    QString albumLayout = QStringLiteral("list");
    QString collectionLayout = QStringLiteral("list");
    QString lastError;

private:
    QJsonObject loadMap() const;
    bool saveMap(const QJsonObject &map);

    QString m_file;
};
