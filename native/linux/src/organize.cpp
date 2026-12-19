#include "organize.h"

#include <QSet>
#include <algorithm>

namespace Organize {

QString albumTitle(const QString &path)
{
    if (path.isEmpty())
        return QStringLiteral("Photos");
    const int slash = path.lastIndexOf(QLatin1Char('/'));
    return slash >= 0 ? path.mid(slash + 1) : path;
}

QVector<Album> buildAlbums(const QVector<PhotoItem> &photos)
{
    QVector<Album> albums;
    QHash<QString, int> indexByPath;
    for (const PhotoItem &photo : photos) {
        auto it = indexByPath.find(photo.album);
        if (it == indexByPath.end()) {
            Album album;
            album.path = photo.album;
            album.name = photo.album.isEmpty() ? QStringLiteral("Photos") : photo.album;
            album.coverPhotoPath = photo.path;
            album.photoCount = 1;
            indexByPath.insert(photo.album, albums.size());
            albums.push_back(album);
        } else {
            Album &album = albums[*it];
            if (album.coverPhotoPath.isEmpty())
                album.coverPhotoPath = photo.path;
            album.photoCount++;
        }
    }
    std::sort(albums.begin(), albums.end(), [](const Album &a, const Album &b) {
        return a.name < b.name;
    });
    return albums;
}

QVector<PhotoItem> albumPhotos(const QVector<PhotoItem> &photos, const QString &albumPath)
{
    QVector<PhotoItem> out;
    for (const PhotoItem &photo : photos) {
        if (photo.album == albumPath)
            out.push_back(photo);
    }
    return out;
}

QVector<PhotoItem> collectionPhotos(const QVector<PhotoItem> &photos, const QStringList &itemPaths)
{
    const QSet<QString> wanted(itemPaths.begin(), itemPaths.end());
    QVector<PhotoItem> out;
    for (const PhotoItem &photo : photos) {
        if (wanted.contains(photo.path))
            out.push_back(photo);
    }
    return out;
}

QVector<PhotoItem> searchPhotos(const QVector<PhotoItem> &photos, const QMap<QString, PhotoNotes> &notes,
                                const QString &query)
{
    const QString q = query.trimmed();
    if (q.isEmpty())
        return photos;
    QVector<PhotoItem> out;
    for (const PhotoItem &photo : photos) {
        if (photo.name.contains(q, Qt::CaseInsensitive)) {
            out.push_back(photo);
            continue;
        }
        const auto it = notes.constFind(photo.path);
        if (it == notes.constEnd())
            continue;
        if (it->comment.contains(q, Qt::CaseInsensitive))
            out.push_back(photo);
        else if (std::any_of(it->tags.begin(), it->tags.end(),
                             [&q](const QString &tag) { return tag.contains(q, Qt::CaseInsensitive); }))
            out.push_back(photo);
    }
    return out;
}

QVector<PhotoItem> favoritePhotos(const QVector<PhotoItem> &photos, const QSet<QString> &favoritePaths)
{
    QVector<PhotoItem> out;
    for (const PhotoItem &photo : photos) {
        if (favoritePaths.contains(photo.path))
            out.push_back(photo);
    }
    return out;
}

} // namespace Organize
