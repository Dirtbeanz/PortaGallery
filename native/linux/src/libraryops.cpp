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

} // namespace LibraryOps
