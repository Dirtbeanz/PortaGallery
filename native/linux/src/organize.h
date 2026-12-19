#pragma once

#include "database.h"
#include "scanner.h"

#include <QMap>
#include <QSet>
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

/** Search by file name, comment, and tags (case-insensitive, trimmed). Empty query matches all. */
QVector<PhotoItem> searchPhotos(const QVector<PhotoItem> &photos, const QMap<QString, PhotoNotes> &notes,
                                const QString &query);

/** Photos whose path is in [favoritePaths], in library order. */
QVector<PhotoItem> favoritePhotos(const QVector<PhotoItem> &photos, const QSet<QString> &favoritePaths);

} // namespace Organize
