#include "database.h"

#include <QDir>
#include <QFileInfo>
#include <sqlite3.h>

struct Database::Stmt {
    sqlite3_stmt *stmt = nullptr;
    ~Stmt() { sqlite3_finalize(stmt); }
};

Database::~Database()
{
    close();
}

bool Database::isOpen() const
{
    return m_db != nullptr;
}

void Database::close()
{
    if (m_db) {
        sqlite3_close(m_db);
        m_db = nullptr;
    }
}

bool Database::exec(const char *sql)
{
    char *err = nullptr;
    if (sqlite3_exec(m_db, sql, nullptr, nullptr, &err) != SQLITE_OK) {
        m_error = err ? QString::fromUtf8(err) : QStringLiteral("SQLite error");
        sqlite3_free(err);
        return false;
    }
    return true;
}

qint64 Database::userId()
{
    Stmt s;
    if (sqlite3_prepare_v2(m_db, "PRAGMA user_version", -1, &s.stmt, nullptr) != SQLITE_OK)
        return -1;
    return sqlite3_step(s.stmt) == SQLITE_ROW ? sqlite3_column_int64(s.stmt, 0) : -1;
}

bool Database::createSchema()
{
    static const char *sql = R"SQL(
        CREATE TABLE favorites (
          path TEXT PRIMARY KEY,
          added_at INTEGER NOT NULL
        );
        CREATE TABLE notes (
          path TEXT PRIMARY KEY,
          tags TEXT NOT NULL DEFAULT '',
          comment TEXT NOT NULL DEFAULT ''
        );
        CREATE TABLE virtual_albums (
          id INTEGER PRIMARY KEY AUTOINCREMENT,
          name TEXT NOT NULL UNIQUE
        );
        CREATE TABLE virtual_album_items (
          album_id INTEGER NOT NULL,
          path TEXT NOT NULL,
          PRIMARY KEY (album_id, path)
        );
        CREATE TABLE photo_cache (
          path TEXT PRIMARY KEY,
          name TEXT NOT NULL,
          album TEXT NOT NULL,
          size_bytes INTEGER NOT NULL,
          modified_at INTEGER NOT NULL,
          is_video INTEGER NOT NULL,
          aspect_ratio REAL NOT NULL DEFAULT 1.0,
          date_taken INTEGER,
          ratio_version INTEGER NOT NULL DEFAULT 0,
          date_version INTEGER NOT NULL DEFAULT 0
        );
        CREATE TABLE date_overrides (
          path TEXT PRIMARY KEY,
          date_taken INTEGER NOT NULL
        );
        CREATE TABLE trash (
          trashed_path TEXT PRIMARY KEY,
          original_path TEXT NOT NULL,
          deleted_at INTEGER NOT NULL
        );
        CREATE TABLE rotation_overrides (
          path TEXT PRIMARY KEY,
          quarter_turns INTEGER NOT NULL
        );
    )SQL";
    return exec(sql);
}

bool Database::migrate(int oldVersion)
{
    // Same order as the Flutter onUpgrade migrations.
    if (oldVersion < 2 && !exec("CREATE TABLE IF NOT EXISTS notes (path TEXT PRIMARY KEY, tags TEXT NOT NULL DEFAULT '', comment TEXT NOT NULL DEFAULT '')"))
        return false;
    if (oldVersion < 3) {
        if (!exec("CREATE TABLE IF NOT EXISTS virtual_albums (id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT NOT NULL UNIQUE)"))
            return false;
        if (!exec("CREATE TABLE IF NOT EXISTS virtual_album_items (album_id INTEGER NOT NULL, path TEXT NOT NULL, PRIMARY KEY (album_id, path))"))
            return false;
    }
    if (oldVersion < 4 && !exec("CREATE TABLE IF NOT EXISTS photo_cache (path TEXT PRIMARY KEY, name TEXT NOT NULL, album TEXT NOT NULL, size_bytes INTEGER NOT NULL, modified_at INTEGER NOT NULL, is_video INTEGER NOT NULL)"))
        return false;
    if (oldVersion < 5) {
        if (!exec("CREATE TABLE IF NOT EXISTS date_overrides (path TEXT PRIMARY KEY, date_taken INTEGER NOT NULL)"))
            return false;
        if (!exec("CREATE TABLE IF NOT EXISTS trash (trashed_path TEXT PRIMARY KEY, original_path TEXT NOT NULL, deleted_at INTEGER NOT NULL)"))
            return false;
    }
    if (oldVersion < 6) {
        if (!exec("ALTER TABLE photo_cache ADD COLUMN aspect_ratio REAL NOT NULL DEFAULT 1.0"))
            return false;
        if (!exec("ALTER TABLE photo_cache ADD COLUMN date_taken INTEGER"))
            return false;
    }
    if (oldVersion < 7 && !exec("CREATE TABLE IF NOT EXISTS rotation_overrides (path TEXT PRIMARY KEY, quarter_turns INTEGER NOT NULL)"))
        return false;
    if (oldVersion < 8 && !exec("ALTER TABLE photo_cache ADD COLUMN ratio_version INTEGER NOT NULL DEFAULT 0"))
        return false;
    if (oldVersion < 9 && !exec("ALTER TABLE photo_cache ADD COLUMN date_version INTEGER NOT NULL DEFAULT 0"))
        return false;
    return true;
}

bool Database::open(const QString &path)
{
    close();
    const QDir dir = QFileInfo(path).absoluteDir();
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        m_error = QStringLiteral("Could not create the data folder.");
        return false;
    }
    if (sqlite3_open_v2(path.toUtf8().constData(), &m_db,
                        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) != SQLITE_OK) {
        m_error = m_db ? QString::fromUtf8(sqlite3_errmsg(m_db)) : QStringLiteral("Could not open the database.");
        close();
        return false;
    }
    sqlite3_busy_timeout(m_db, 5000);

    const qint64 version = userId();
    if (version < 0 || version > 9) {
        m_error = QStringLiteral("Database version %1 is newer than supported version 9.").arg(version);
        close();
        return false;
    }
    if (version == 0) {
        if (!exec("BEGIN") || !createSchema() || !exec("PRAGMA user_version = 9") || !exec("COMMIT")) {
            exec("ROLLBACK");
            close();
            return false;
        }
        return true;
    }
    if (version < 9) {
        if (!exec("BEGIN") || !migrate(static_cast<int>(version)) ||
            !exec("PRAGMA user_version = 9") || !exec("COMMIT")) {
            exec("ROLLBACK");
            close();
            return false;
        }
    }
    return true;
}

bool Database::addFavorite(const QString &path, qint64 addedAt)
{
    Stmt s;
    if (sqlite3_prepare_v2(m_db,
            "INSERT OR REPLACE INTO favorites (path, added_at) VALUES (?, ?)", -1, &s.stmt, nullptr) != SQLITE_OK) {
        m_error = sqlite3_errmsg(m_db);
        return false;
    }
    sqlite3_bind_text(s.stmt, 1, path.toUtf8().constData(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(s.stmt, 2, addedAt);
    return sqlite3_step(s.stmt) == SQLITE_DONE;
}

bool Database::removeFavorite(const QString &path)
{
    Stmt s;
    if (sqlite3_prepare_v2(m_db, "DELETE FROM favorites WHERE path = ?", -1, &s.stmt, nullptr) != SQLITE_OK)
        return false;
    sqlite3_bind_text(s.stmt, 1, path.toUtf8().constData(), -1, SQLITE_TRANSIENT);
    return sqlite3_step(s.stmt) == SQLITE_DONE;
}

QStringList Database::favoritePaths() const
{
    QStringList out;
    Stmt s;
    if (sqlite3_prepare_v2(m_db, "SELECT path FROM favorites", -1, &s.stmt, nullptr) != SQLITE_OK)
        return out;
    while (sqlite3_step(s.stmt) == SQLITE_ROW)
        out << QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(s.stmt, 0)));
    return out;
}

bool Database::saveNotes(const QString &path, const QStringList &tags, const QString &comment)
{
    Stmt s;
    if (sqlite3_prepare_v2(m_db,
            "INSERT OR REPLACE INTO notes (path, tags, comment) VALUES (?, ?, ?)", -1, &s.stmt, nullptr) != SQLITE_OK)
        return false;
    sqlite3_bind_text(s.stmt, 1, path.toUtf8().constData(), -1, SQLITE_TRANSIENT);
    const QByteArray joined = tags.join(',').toUtf8();
    sqlite3_bind_text(s.stmt, 2, joined.constData(), -1, SQLITE_TRANSIENT);
    const QByteArray text = comment.trimmed().toUtf8();
    sqlite3_bind_text(s.stmt, 3, text.constData(), -1, SQLITE_TRANSIENT);
    return sqlite3_step(s.stmt) == SQLITE_DONE;
}

bool Database::removeNotes(const QString &path)
{
    Stmt s;
    if (sqlite3_prepare_v2(m_db, "DELETE FROM notes WHERE path = ?", -1, &s.stmt, nullptr) != SQLITE_OK)
        return false;
    sqlite3_bind_text(s.stmt, 1, path.toUtf8().constData(), -1, SQLITE_TRANSIENT);
    return sqlite3_step(s.stmt) == SQLITE_DONE;
}

QMap<QString, PhotoNotes> Database::allNotes() const
{
    QMap<QString, PhotoNotes> out;
    Stmt s;
    if (sqlite3_prepare_v2(m_db, "SELECT path, tags, comment FROM notes", -1, &s.stmt, nullptr) != SQLITE_OK)
        return out;
    while (sqlite3_step(s.stmt) == SQLITE_ROW) {
        PhotoNotes n;
        for (const QString &part : QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(s.stmt, 1)))
                                          .split(QLatin1Char(','))) {
            const QString tag = part.trimmed();
            if (!tag.isEmpty())
                n.tags << tag;
        }
        n.comment = QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(s.stmt, 2)));
        out.insert(QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(s.stmt, 0))), n);
    }
    return out;
}

QVector<VirtualAlbum> Database::virtualAlbums() const
{
    QVector<VirtualAlbum> out;
    Stmt s;
    if (sqlite3_prepare_v2(m_db, "SELECT id, name FROM virtual_albums ORDER BY name", -1, &s.stmt, nullptr) != SQLITE_OK)
        return out;
    while (sqlite3_step(s.stmt) == SQLITE_ROW)
        out.push_back({sqlite3_column_int64(s.stmt, 0),
                       QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(s.stmt, 1)))});
    return out;
}

std::optional<qint64> Database::createVirtualAlbum(const QString &name)
{
    Stmt s;
    if (sqlite3_prepare_v2(m_db, "INSERT INTO virtual_albums (name) VALUES (?)", -1, &s.stmt, nullptr) != SQLITE_OK)
        return std::nullopt;
    sqlite3_bind_text(s.stmt, 1, name.toUtf8().constData(), -1, SQLITE_TRANSIENT);
    if (sqlite3_step(s.stmt) != SQLITE_DONE)
        return std::nullopt;
    return sqlite3_last_insert_rowid(m_db);
}

bool Database::renameVirtualAlbum(qint64 id, const QString &name)
{
    Stmt s;
    if (sqlite3_prepare_v2(m_db, "UPDATE virtual_albums SET name = ? WHERE id = ?", -1, &s.stmt, nullptr) != SQLITE_OK)
        return false;
    sqlite3_bind_text(s.stmt, 1, name.toUtf8().constData(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(s.stmt, 2, id);
    return sqlite3_step(s.stmt) == SQLITE_DONE;
}

bool Database::deleteVirtualAlbum(qint64 id)
{
    Stmt items;
    if (sqlite3_prepare_v2(m_db, "DELETE FROM virtual_album_items WHERE album_id = ?", -1, &items.stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(items.stmt, 1, id);
        sqlite3_step(items.stmt);
    }
    Stmt s;
    if (sqlite3_prepare_v2(m_db, "DELETE FROM virtual_albums WHERE id = ?", -1, &s.stmt, nullptr) != SQLITE_OK)
        return false;
    sqlite3_bind_int64(s.stmt, 1, id);
    return sqlite3_step(s.stmt) == SQLITE_DONE;
}

bool Database::addToVirtualAlbum(qint64 albumId, const QString &path)
{
    Stmt s;
    if (sqlite3_prepare_v2(m_db,
            "INSERT OR IGNORE INTO virtual_album_items (album_id, path) VALUES (?, ?)", -1, &s.stmt, nullptr) != SQLITE_OK)
        return false;
    sqlite3_bind_int64(s.stmt, 1, albumId);
    sqlite3_bind_text(s.stmt, 2, path.toUtf8().constData(), -1, SQLITE_TRANSIENT);
    return sqlite3_step(s.stmt) == SQLITE_DONE;
}

bool Database::removeFromVirtualAlbum(qint64 albumId, const QString &path)
{
    Stmt s;
    if (sqlite3_prepare_v2(m_db,
            "DELETE FROM virtual_album_items WHERE album_id = ? AND path = ?", -1, &s.stmt, nullptr) != SQLITE_OK)
        return false;
    sqlite3_bind_int64(s.stmt, 1, albumId);
    sqlite3_bind_text(s.stmt, 2, path.toUtf8().constData(), -1, SQLITE_TRANSIENT);
    return sqlite3_step(s.stmt) == SQLITE_DONE;
}

QStringList Database::virtualAlbumItems(qint64 albumId) const
{
    QStringList out;
    Stmt s;
    if (sqlite3_prepare_v2(m_db,
            "SELECT path FROM virtual_album_items WHERE album_id = ?", -1, &s.stmt, nullptr) != SQLITE_OK)
        return out;
    sqlite3_bind_int64(s.stmt, 1, albumId);
    while (sqlite3_step(s.stmt) == SQLITE_ROW)
        out << QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(s.stmt, 0)));
    return out;
}

QMap<qint64, int> Database::virtualAlbumCounts() const
{
    QMap<qint64, int> out;
    Stmt s;
    if (sqlite3_prepare_v2(m_db,
            "SELECT album_id, COUNT(*) FROM virtual_album_items GROUP BY album_id", -1, &s.stmt, nullptr) != SQLITE_OK)
        return out;
    while (sqlite3_step(s.stmt) == SQLITE_ROW)
        out.insert(sqlite3_column_int64(s.stmt, 0), sqlite3_column_int(s.stmt, 1));
    return out;
}

QVector<CachedPhoto> Database::loadPhotoCache() const
{
    QVector<CachedPhoto> out;
    Stmt s;
    if (sqlite3_prepare_v2(m_db,
            "SELECT path, name, album, size_bytes, modified_at, is_video, aspect_ratio, "
            "date_taken, ratio_version, date_version FROM photo_cache", -1, &s.stmt, nullptr) != SQLITE_OK)
        return out;
    while (sqlite3_step(s.stmt) == SQLITE_ROW) {
        CachedPhoto p;
        auto text = [&](int col) {
            return QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(s.stmt, col)));
        };
        p.path = text(0);
        p.name = text(1);
        p.album = text(2);
        p.sizeBytes = sqlite3_column_int64(s.stmt, 3);
        p.modifiedAt = sqlite3_column_int64(s.stmt, 4);
        p.isVideo = sqlite3_column_int(s.stmt, 5) != 0;
        p.aspectRatio = sqlite3_column_double(s.stmt, 6);
        if (sqlite3_column_type(s.stmt, 7) != SQLITE_NULL)
            p.dateTaken = sqlite3_column_int64(s.stmt, 7);
        p.ratioVersion = sqlite3_column_int(s.stmt, 8);
        p.dateVersion = sqlite3_column_int(s.stmt, 9);
        out.push_back(p);
    }
    return out;
}

bool Database::savePhotoCache(const QVector<CachedPhoto> &photos)
{
    if (!exec("BEGIN"))
        return false;
    Stmt del;
    sqlite3_prepare_v2(m_db, "DELETE FROM photo_cache", -1, &del.stmt, nullptr);
    sqlite3_step(del.stmt);
    Stmt ins;
    if (sqlite3_prepare_v2(m_db,
            "INSERT OR REPLACE INTO photo_cache (path, name, album, size_bytes, modified_at, "
            "is_video, aspect_ratio, date_taken, ratio_version, date_version) "
            "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)", -1, &ins.stmt, nullptr) != SQLITE_OK) {
        exec("ROLLBACK");
        return false;
    }
    for (const CachedPhoto &p : photos) {
        sqlite3_reset(ins.stmt);
        sqlite3_clear_bindings(ins.stmt);
        const QByteArray path = p.path.toUtf8();
        const QByteArray name = p.name.toUtf8();
        const QByteArray album = p.album.toUtf8();
        sqlite3_bind_text(ins.stmt, 1, path.constData(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(ins.stmt, 2, name.constData(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(ins.stmt, 3, album.constData(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(ins.stmt, 4, p.sizeBytes);
        sqlite3_bind_int64(ins.stmt, 5, p.modifiedAt);
        sqlite3_bind_int(ins.stmt, 6, p.isVideo ? 1 : 0);
        sqlite3_bind_double(ins.stmt, 7, p.aspectRatio);
        if (p.dateTaken)
            sqlite3_bind_int64(ins.stmt, 8, *p.dateTaken);
        else
            sqlite3_bind_null(ins.stmt, 8);
        sqlite3_bind_int(ins.stmt, 9, p.ratioVersion);
        sqlite3_bind_int(ins.stmt, 10, p.dateVersion);
        if (sqlite3_step(ins.stmt) != SQLITE_DONE) {
            exec("ROLLBACK");
            return false;
        }
    }
    return exec("COMMIT");
}

bool Database::removeMissingPaths(const QStringList &paths)
{
    if (!exec("BEGIN"))
        return false;
    static const char *tables[] = {"favorites", "notes", "date_overrides", "rotation_overrides"};
    for (const char *table : tables) {
        const QByteArray sql = QByteArray("DELETE FROM ") + table + " WHERE path = ?";
        Stmt s;
        if (sqlite3_prepare_v2(m_db, sql.constData(), -1, &s.stmt, nullptr) != SQLITE_OK) {
            exec("ROLLBACK");
            return false;
        }
        for (const QString &path : paths) {
            sqlite3_reset(s.stmt);
            sqlite3_clear_bindings(s.stmt);
            sqlite3_bind_text(s.stmt, 1, path.toUtf8().constData(), -1, SQLITE_TRANSIENT);
            sqlite3_step(s.stmt);
        }
    }
    Stmt items;
    if (sqlite3_prepare_v2(m_db, "DELETE FROM virtual_album_items WHERE path = ?", -1, &items.stmt, nullptr) == SQLITE_OK) {
        for (const QString &path : paths) {
            sqlite3_reset(items.stmt);
            sqlite3_clear_bindings(items.stmt);
            sqlite3_bind_text(items.stmt, 1, path.toUtf8().constData(), -1, SQLITE_TRANSIENT);
            sqlite3_step(items.stmt);
        }
    }
    return exec("COMMIT");
}

QMap<QString, qint64> Database::dateOverrides() const
{
    QMap<QString, qint64> out;
    Stmt s;
    if (sqlite3_prepare_v2(m_db, "SELECT path, date_taken FROM date_overrides", -1, &s.stmt, nullptr) != SQLITE_OK)
        return out;
    while (sqlite3_step(s.stmt) == SQLITE_ROW)
        out.insert(QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(s.stmt, 0))),
                   sqlite3_column_int64(s.stmt, 1));
    return out;
}

bool Database::setDateOverride(const QString &path, qint64 dateTakenMs)
{
    Stmt s;
    if (sqlite3_prepare_v2(m_db,
            "INSERT OR REPLACE INTO date_overrides (path, date_taken) VALUES (?, ?)", -1, &s.stmt, nullptr) != SQLITE_OK)
        return false;
    sqlite3_bind_text(s.stmt, 1, path.toUtf8().constData(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(s.stmt, 2, dateTakenMs);
    return sqlite3_step(s.stmt) == SQLITE_DONE;
}

bool Database::clearDateOverride(const QString &path)
{
    Stmt s;
    if (sqlite3_prepare_v2(m_db, "DELETE FROM date_overrides WHERE path = ?", -1, &s.stmt, nullptr) != SQLITE_OK)
        return false;
    sqlite3_bind_text(s.stmt, 1, path.toUtf8().constData(), -1, SQLITE_TRANSIENT);
    return sqlite3_step(s.stmt) == SQLITE_DONE;
}

QMap<QString, int> Database::rotationOverrides() const
{
    QMap<QString, int> out;
    Stmt s;
    if (sqlite3_prepare_v2(m_db, "SELECT path, quarter_turns FROM rotation_overrides", -1, &s.stmt, nullptr) != SQLITE_OK)
        return out;
    while (sqlite3_step(s.stmt) == SQLITE_ROW)
        out.insert(QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(s.stmt, 0))),
                   sqlite3_column_int(s.stmt, 1));
    return out;
}

bool Database::setRotationOverride(const QString &path, int quarterTurns)
{
    Stmt s;
    if (sqlite3_prepare_v2(m_db,
            "INSERT OR REPLACE INTO rotation_overrides (path, quarter_turns) VALUES (?, ?)", -1, &s.stmt, nullptr) != SQLITE_OK)
        return false;
    sqlite3_bind_text(s.stmt, 1, path.toUtf8().constData(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(s.stmt, 2, quarterTurns);
    return sqlite3_step(s.stmt) == SQLITE_DONE;
}

QVector<TrashEntry> Database::trashItems() const
{
    QVector<TrashEntry> out;
    Stmt s;
    if (sqlite3_prepare_v2(m_db,
            "SELECT trashed_path, original_path, deleted_at FROM trash", -1, &s.stmt, nullptr) != SQLITE_OK)
        return out;
    while (sqlite3_step(s.stmt) == SQLITE_ROW) {
        out.push_back({
            QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(s.stmt, 0))),
            QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(s.stmt, 1))),
            sqlite3_column_int64(s.stmt, 2),
        });
    }
    return out;
}

bool Database::addTrashItem(const TrashEntry &entry)
{
    Stmt s;
    if (sqlite3_prepare_v2(m_db,
            "INSERT OR REPLACE INTO trash (trashed_path, original_path, deleted_at) VALUES (?, ?, ?)", -1, &s.stmt, nullptr) != SQLITE_OK)
        return false;
    sqlite3_bind_text(s.stmt, 1, entry.trashedPath.toUtf8().constData(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(s.stmt, 2, entry.originalPath.toUtf8().constData(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(s.stmt, 3, entry.deletedAt);
    return sqlite3_step(s.stmt) == SQLITE_DONE;
}

bool Database::removeTrashItem(const QString &trashedPath)
{
    Stmt s;
    if (sqlite3_prepare_v2(m_db, "DELETE FROM trash WHERE trashed_path = ?", -1, &s.stmt, nullptr) != SQLITE_OK)
        return false;
    sqlite3_bind_text(s.stmt, 1, trashedPath.toUtf8().constData(), -1, SQLITE_TRANSIENT);
    return sqlite3_step(s.stmt) == SQLITE_DONE;
}

bool Database::clearTrash()
{
    return exec("DELETE FROM trash");
}

namespace {

bool migrateSimpleTable(sqlite3 *db, const char *copySql, const char *deleteSql,
                        const QString &oldPath, const QString &newPath)
{
    sqlite3_stmt *stmt = nullptr;
    if (sqlite3_prepare_v2(db, copySql, -1, &stmt, nullptr) != SQLITE_OK)
        return false;
    const QByteArray next = newPath.toUtf8();
    const QByteArray prev = oldPath.toUtf8();
    sqlite3_bind_text(stmt, 1, next.constData(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, prev.constData(), -1, SQLITE_TRANSIENT);
    const bool copied = sqlite3_step(stmt) == SQLITE_DONE;
    sqlite3_finalize(stmt);
    if (!copied)
        return false;
    if (sqlite3_prepare_v2(db, deleteSql, -1, &stmt, nullptr) != SQLITE_OK)
        return false;
    sqlite3_bind_text(stmt, 1, prev.constData(), -1, SQLITE_TRANSIENT);
    const bool removed = sqlite3_step(stmt) == SQLITE_DONE;
    sqlite3_finalize(stmt);
    return removed;
}

} // namespace

bool Database::migratePath(const QString &oldPath, const QString &newPath)
{
    if (oldPath == newPath)
        return true;
    if (!exec("BEGIN"))
        return false;
    const bool ok =
        migrateSimpleTable(m_db,
                           "INSERT OR REPLACE INTO favorites (path, added_at) SELECT ?, added_at FROM favorites WHERE path = ?",
                           "DELETE FROM favorites WHERE path = ?", oldPath, newPath) &&
        migrateSimpleTable(m_db,
                           "INSERT OR REPLACE INTO notes (path, tags, comment) SELECT ?, tags, comment FROM notes WHERE path = ?",
                           "DELETE FROM notes WHERE path = ?", oldPath, newPath) &&
        migrateSimpleTable(m_db,
                           "INSERT OR REPLACE INTO date_overrides (path, date_taken) SELECT ?, date_taken FROM date_overrides WHERE path = ?",
                           "DELETE FROM date_overrides WHERE path = ?", oldPath, newPath) &&
        migrateSimpleTable(m_db,
                           "INSERT OR REPLACE INTO rotation_overrides (path, quarter_turns) SELECT ?, quarter_turns FROM rotation_overrides WHERE path = ?",
                           "DELETE FROM rotation_overrides WHERE path = ?", oldPath, newPath) &&
        migrateSimpleTable(m_db,
                           "INSERT OR IGNORE INTO virtual_album_items (album_id, path) SELECT album_id, ? FROM virtual_album_items WHERE path = ?",
                           "DELETE FROM virtual_album_items WHERE path = ?", oldPath, newPath);
    if (!ok || !exec("COMMIT")) {
        exec("ROLLBACK");
        return false;
    }
    return true;
}
