#pragma once

#include "database.h"
#include "scanner.h"

#include <QPair>
#include <QString>
#include <QVector>
#include <functional>
#include <optional>

/** File actions used by the viewer. Rules match TrashManager on Android. */
namespace LibraryOps {

/** Name inside .trash: "<stamp>_<name>", then "<stamp>_<n>_<name>" on clash. */
QString uniqueTrashName(const QString &name, qint64 stampMs,
                        const std::function<bool(const QString &)> &exists);

/** Moves a photo to <libraryRoot>/.trash and returns its trash entry. */
std::optional<TrashEntry> trashPhoto(const QString &libraryRoot, const QString &photoPath, qint64 nowMs);

/** Moves a trashed file back to its original folder. Returns the restored path, or nullopt. */
std::optional<QString> restoreTrashItem(const TrashEntry &item);

/** Deletes trashed files from disk. Returns the original paths of the entries. */
QStringList removeTrashFiles(const QVector<TrashEntry> &items);

/** Same rule as Flutter PhotoService.uniqueTargetPath. */
QString uniqueTargetPath(const QString &dir, const QString &fileName, const QString &excludePath = {});

/** Rename a folder album. False for bad names or a missing target folder. */
bool renameAlbum(const QString &libraryRoot, const QString &albumPath, const QString &newName);

/** Move files in an album folder to the library root. Returns old-to-new path pairs. */
QVector<QPair<QString, QString>> dissolveAlbum(const QString &libraryRoot, const QString &albumPath);

/** Move photos into an album folder (empty path for the root). Returns old-to-new path pairs. */
QVector<QPair<QString, QString>> movePhotosToAlbum(const QString &libraryRoot,
                                                   const QVector<PhotoItem> &photos,
                                                   const QString &albumPath);

/** Move all photos in an album (including nested folders) to the trash, then remove the folder. */
QVector<TrashEntry> trashAlbum(const QString &libraryRoot, const QString &albumPath,
                               const QVector<PhotoItem> &photos, qint64 nowMs);

} // namespace LibraryOps
