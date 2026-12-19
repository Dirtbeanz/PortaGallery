#pragma once

#include "scanner.h"

#include <QString>
#include <QStringList>
#include <QVector>

/** One folder album card. Matches the Android Album model. */
struct Album {
    QString name;
    QString path; ///< Folder path relative to the library root, or empty at root.
    QString coverPhotoPath;
    int photoCount = 0;
};

/** Pure album and collection filters. Rules match the Android app. */
namespace Organize {

QString albumTitle(const QString &path);

/** Builds folder albums from photos, including the root album when it has photos. */
QVector<Album> buildAlbums(const QVector<PhotoItem> &photos);

/** Photos in one folder album (exact folder match). */
QVector<PhotoItem> albumPhotos(const QVector<PhotoItem> &photos, const QString &albumPath);

/** Photos in a virtual collection, in library order. */
QVector<PhotoItem> collectionPhotos(const QVector<PhotoItem> &photos, const QStringList &itemPaths);

} // namespace Organize
