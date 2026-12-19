#include "libraryops.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace LibraryOps {

QString uniqueTrashName(const QString &name, qint64 stampMs,
                        const std::function<bool(const QString &)> &exists)
{
    QString candidate = QStringLiteral("%1_%2").arg(stampMs).arg(name);
    int counter = 1;
    while (exists(candidate)) {
        candidate = QStringLiteral("%1_%2_%3").arg(stampMs).arg(counter).arg(name);
        counter++;
    }
    return candidate;
}

std::optional<TrashEntry> trashPhoto(const QString &libraryRoot, const QString &photoPath, qint64 nowMs)
{
    const QFileInfo source(photoPath);
    if (!source.isFile())
        return std::nullopt;
    QDir trashDir(QDir(libraryRoot).filePath(QStringLiteral(".trash")));
    if (!trashDir.exists() && !QDir().mkpath(trashDir.absolutePath()))
        return std::nullopt;

    const QString name = uniqueTrashName(source.fileName(), nowMs, [&](const QString &candidate) {
        return trashDir.exists(candidate);
    });
    const QString target = trashDir.filePath(name);
    bool moved = QFile::rename(source.absoluteFilePath(), target);
    if (!moved && QFile::copy(source.absoluteFilePath(), target)) {
        moved = QFile::remove(source.absoluteFilePath());
        if (!moved)
            QFile::remove(target);
    }
    if (!moved)
        return std::nullopt;
    return TrashEntry{target, source.absoluteFilePath(), nowMs};
}

QString uniqueTargetPath(const QString &dir, const QString &fileName, const QString &excludePath)
{
    const QDir folder(dir);
    QString target = folder.filePath(fileName);
    if (target == excludePath || !QFileInfo::exists(target))
        return target;
    const int dot = fileName.lastIndexOf(QLatin1Char('.'));
    const QString base = dot > 0 ? fileName.left(dot) : fileName;
    const QString ext = dot > 0 ? fileName.mid(dot) : QString();
    int counter = 1;
    while (true) {
        target = folder.filePath(QStringLiteral("%1_%2%3").arg(base).arg(counter).arg(ext));
        if (target == excludePath || !QFileInfo::exists(target))
            return target;
        counter++;
    }
}

std::optional<QString> restoreTrashItem(const TrashEntry &item)
{
    const QFileInfo source(item.trashedPath);
    if (!source.isFile())
        return std::nullopt;
    const QFileInfo original(item.originalPath);
    const QDir dir = original.absoluteDir();
    if (!dir.exists() && !QDir().mkpath(dir.absolutePath()))
        return std::nullopt;
    const QString target = uniqueTargetPath(dir.absolutePath(), original.fileName());
    bool moved = QFile::rename(source.absoluteFilePath(), target);
    if (!moved && QFile::copy(source.absoluteFilePath(), target)) {
        moved = QFile::remove(source.absoluteFilePath());
        if (!moved)
            QFile::remove(target);
    }
    if (!moved)
        return std::nullopt;
    return target;
}

QStringList removeTrashFiles(const QVector<TrashEntry> &items)
{
    QStringList originals;
    for (const TrashEntry &item : items) {
        QFile::remove(item.trashedPath);
        originals << item.originalPath;
    }
    return originals;
}

bool renameAlbum(const QString &libraryRoot, const QString &albumPath, const QString &newName)
{
    const QString name = newName.trimmed();
    if (albumPath.isEmpty() || name.isEmpty() || name.contains(QLatin1Char('/')) || name.contains(QLatin1Char('\\')))
        return false;
    if (name == QLatin1String(".") || name == QLatin1String(".."))
        return false;
    const QFileInfo source(QDir(libraryRoot).filePath(albumPath));
    if (!source.isDir() || source.isSymLink())
        return false;
    const QString target = QDir(source.absolutePath()).filePath(name);
    if (QFileInfo::exists(target))
        return false;
    return QDir().rename(source.absoluteFilePath(), target);
}

QVector<QPair<QString, QString>> dissolveAlbum(const QString &libraryRoot, const QString &albumPath)
{
    QVector<QPair<QString, QString>> moves;
    if (albumPath.isEmpty())
        return moves;
    const QDir dir(QDir(libraryRoot).filePath(albumPath));
    if (!dir.exists())
        return moves;
    const QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::Hidden | QDir::System, QDir::Name);
    for (const QFileInfo &entry : entries) {
        if (entry.isSymLink() || !entry.isFile())
            continue;
        const QString target = uniqueTargetPath(libraryRoot, entry.fileName());
        if (QDir().rename(entry.absoluteFilePath(), target))
            moves.append({entry.absoluteFilePath(), target});
    }
    // Only removes the folder when it is empty, so nested albums keep their files.
    QDir().rmdir(dir.absolutePath());
    return moves;
}

QVector<QPair<QString, QString>> movePhotosToAlbum(const QString &libraryRoot,
                                                   const QVector<PhotoItem> &photos,
                                                   const QString &albumPath)
{
    QVector<QPair<QString, QString>> moves;
    const QString targetDir = albumPath.isEmpty() ? QDir(libraryRoot).absolutePath()
                                                  : QDir(libraryRoot).filePath(albumPath);
    if (!QDir().mkpath(targetDir))
        return moves;
    for (const PhotoItem &photo : photos) {
        const QFileInfo source(photo.path);
        if (!source.isFile())
            continue;
        const QString target = uniqueTargetPath(targetDir, photo.name, photo.path);
        if (source.absoluteFilePath() == target)
            continue;
        if (QDir().rename(source.absoluteFilePath(), target))
            moves.append({source.absoluteFilePath(), target});
    }
    return moves;
}

QVector<TrashEntry> trashAlbum(const QString &libraryRoot, const QString &albumPath,
                               const QVector<PhotoItem> &photos, qint64 nowMs)
{
    QVector<TrashEntry> entries;
    if (albumPath.isEmpty())
        return entries;
    const QString prefix = albumPath + QLatin1Char('/');
    for (const PhotoItem &photo : photos) {
        if (photo.album != albumPath && !photo.album.startsWith(prefix))
            continue;
        const auto entry = trashPhoto(libraryRoot, photo.path, nowMs);
        if (entry)
            entries.push_back(*entry);
    }
    QDir(QDir(libraryRoot).filePath(albumPath)).removeRecursively();
    return entries;
}

} // namespace LibraryOps
