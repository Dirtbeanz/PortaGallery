#pragma once

#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>
#include <optional>

struct sqlite3;

/** One photo_cache row. */
struct CachedPhoto {
    QString path;
    QString name;
    QString album;
    qint64 sizeBytes = 0;
    qint64 modifiedAt = 0;
    bool isVideo = false;
    double aspectRatio = 1.0;
    std::optional<qint64> dateTaken;
    int ratioVersion = 0;
    int dateVersion = 0;
};

struct PhotoNotes {
    QStringList tags;
    QString comment;
};

struct VirtualAlbum {
    qint64 id = 0;
    QString name;
};

struct TrashEntry {
    QString trashedPath;
    QString originalPath;
    qint64 deletedAt = 0;
};

/**
 * SQLite layer for photo_gallery.db, schema version 9.
 * Must stay compatible with the Flutter and Android apps (spec section 3.3).
 */
class Database {
public:
    Database() = default;
    ~Database();
    Database(const Database &) = delete;
    Database &operator=(const Database &) = delete;

    bool open(const QString &path);
    void close();
    bool isOpen() const;
    QString lastError() const { return m_error; }

    // Favorites
    bool addFavorite(const QString &path, qint64 addedAt);
    bool removeFavorite(const QString &path);
    QStringList favoritePaths() const;

    // Notes
    bool saveNotes(const QString &path, const QStringList &tags, const QString &comment);
    bool removeNotes(const QString &path);
    QMap<QString, PhotoNotes> allNotes() const;

    // Virtual albums (collections)
    QVector<VirtualAlbum> virtualAlbums() const;
    std::optional<qint64> createVirtualAlbum(const QString &name);
    bool renameVirtualAlbum(qint64 id, const QString &name);
    bool deleteVirtualAlbum(qint64 id);
    bool addToVirtualAlbum(qint64 albumId, const QString &path);
    bool removeFromVirtualAlbum(qint64 albumId, const QString &path);
    QStringList virtualAlbumItems(qint64 albumId) const;
    QMap<qint64, int> virtualAlbumCounts() const;

    // Photo cache
    QVector<CachedPhoto> loadPhotoCache() const;
    bool savePhotoCache(const QVector<CachedPhoto> &photos);
    bool removeMissingPaths(const QStringList &paths);

    // Date and rotation overrides
    QMap<QString, qint64> dateOverrides() const;
    bool setDateOverride(const QString &path, qint64 dateTakenMs);
    bool clearDateOverride(const QString &path);
    QMap<QString, int> rotationOverrides() const;
    bool setRotationOverride(const QString &path, int quarterTurns);

    // Trash
    QVector<TrashEntry> trashItems() const;
    bool addTrashItem(const TrashEntry &entry);
    bool removeTrashItem(const QString &trashedPath);
    bool clearTrash();

    /** Moves metadata rows from oldPath to newPath (for rename or restore with a clash). */
    bool migratePath(const QString &oldPath, const QString &newPath);

private:
    struct Stmt;

    bool exec(const char *sql);
    bool createSchema();
    bool migrate(int oldVersion);
    qint64 userId();

    sqlite3 *m_db = nullptr;
    mutable QString m_error;
};
