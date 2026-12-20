#include "transfer.h"

#include "exif.h"
#include "libraryops.h"
#include "mediatypes.h"
#include "videodate.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace {

std::optional<QString> targetDir(const QString &libraryRoot, const QString &subFolder)
{
    if (libraryRoot.isEmpty())
        return std::nullopt;
    const QString name = subFolder.trimmed();
    if (name.isEmpty())
        return QDir(libraryRoot).absolutePath();
    if (name.startsWith(QLatin1Char('/')) || name.contains(QLatin1Char('\\')))
        return std::nullopt;
    for (const QString &part : name.split(QLatin1Char('/'))) {
        if (part.isEmpty() || part == QLatin1String(".") || part == QLatin1String(".."))
            return std::nullopt;
    }
    return QDir(libraryRoot).filePath(name);
}

/** Copies a file into [dir] under a unique name. Null on failure. */
std::optional<QString> copyToUnique(const QString &sourcePath, const QString &dir)
{
    const QFileInfo source(sourcePath);
    if (!source.isFile() || !QDir().mkpath(dir))
        return std::nullopt;
    const QString target = LibraryOps::uniqueTargetPath(dir, source.fileName());
    if (!QFile::copy(sourcePath, target)) {
        QFile::remove(target);
        return std::nullopt;
    }
    return target;
}

} // namespace

namespace PhotoTransfer {

std::optional<QString> importFile(const QString &libraryRoot, const QString &sourcePath,
                                  const QString &subFolder)
{
    const auto dir = targetDir(libraryRoot, subFolder);
    if (!dir)
        return std::nullopt;
    const auto target = copyToUnique(sourcePath, *dir);
    if (!target)
        return std::nullopt;

    const QFileInfo source(sourcePath);
    qint64 stamp = 0;
    const auto date = MediaTypes::isVideoPath(sourcePath)
                          ? VideoDate::readDateTaken(sourcePath)
                          : Exif::readDateTaken(sourcePath);
    if (date)
        stamp = *date;
    else if (source.lastModified().toMSecsSinceEpoch() > 0)
        stamp = source.lastModified().toMSecsSinceEpoch();
    if (stamp > 0) {
        QFile file(*target);
        if (file.open(QIODevice::ReadOnly))
            file.setFileTime(QDateTime::fromMSecsSinceEpoch(stamp), QFileDevice::FileModificationTime);
    }
    return target;
}

std::optional<QString> exportFile(const QString &sourcePath, const QString &targetDirPath)
{
    return copyToUnique(sourcePath, targetDirPath);
}

} // namespace PhotoTransfer
