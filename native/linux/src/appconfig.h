#pragma once

#include <QString>

struct AppConfig {
    QString libraryPath;
    bool showHiddenFolders = false;
};

QString appDataDir();
AppConfig loadConfig(const QString &dataDir);
bool saveConfig(const QString &dataDir, const AppConfig &config,
                QString *errorOut = nullptr);
