#include "apppaths.h"

#include <QDir>
#include <QStandardPaths>

namespace AppPaths {

QString dataDir()
{
    const QString base =
        QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return QDir(base).filePath(QString::fromLatin1(DataDirName));
}

QString configFile()
{
    return QDir(dataDir()).filePath(QString::fromLatin1(ConfigFile));
}

QString databaseFile()
{
    return QDir(dataDir()).filePath(QString::fromLatin1(DatabaseFile));
}

QString nativeCacheFile()
{
    return QDir(dataDir()).filePath(QString::fromLatin1(NativeCacheFile));
}

QString thumbnailsDir()
{
    return QDir(dataDir()).filePath(QString::fromLatin1(ThumbnailsDir));
}

} // namespace AppPaths
