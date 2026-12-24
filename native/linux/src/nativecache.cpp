#include "nativecache.h"

#include <QDir>
#include <QFileInfo>
#include <sqlite3.h>

namespace {

struct Stmt {
    sqlite3_stmt *stmt = nullptr;
    ~Stmt() { sqlite3_finalize(stmt); }
};

} // namespace

NativeCache::~NativeCache()
{
    close();
}

bool NativeCache::isOpen() const
{
    return m_db != nullptr;
}

void NativeCache::close()
{
    if (m_db) {
        sqlite3_close(m_db);
        m_db = nullptr;
    }
}

bool NativeCache::exec(const char *sql)
{
    char *err = nullptr;
    if (sqlite3_exec(m_db, sql, nullptr, nullptr, &err) != SQLITE_OK) {
        m_error = err ? QString::fromUtf8(err) : QStringLiteral("SQLite error");
        sqlite3_free(err);
        return false;
    }
    return true;
}

bool NativeCache::open(const QString &path)
{
    close();
    const QDir dir = QFileInfo(path).absoluteDir();
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        m_error = QStringLiteral("Could not create the data folder.");
        return false;
    }
    if (sqlite3_open_v2(path.toUtf8().constData(), &m_db,
                        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) != SQLITE_OK) {
        m_error = m_db ? QString::fromUtf8(sqlite3_errmsg(m_db))
                       : QStringLiteral("Could not open the native cache.");
        close();
        return false;
    }
    sqlite3_busy_timeout(m_db, 5000);
    static const char *sql =
        "CREATE TABLE IF NOT EXISTS cache ("
        "kind TEXT NOT NULL,"
        "path TEXT NOT NULL,"
        "size_bytes INTEGER NOT NULL,"
        "modified_at INTEGER NOT NULL,"
        "value TEXT NOT NULL,"
        "PRIMARY KEY (kind, path))";
    if (!exec(sql)) {
        close();
        return false;
    }
    return true;
}

QHash<QString, NativeCacheEntry> NativeCache::load(const QString &kind) const
{
    QHash<QString, NativeCacheEntry> out;
    if (!m_db)
        return out;
    Stmt s;
    if (sqlite3_prepare_v2(m_db,
            "SELECT path, size_bytes, modified_at, value FROM cache WHERE kind = ?", -1,
            &s.stmt, nullptr) != SQLITE_OK) {
        m_error = sqlite3_errmsg(m_db);
        return out;
    }
    const QByteArray kindUtf8 = kind.toUtf8();
    sqlite3_bind_text(s.stmt, 1, kindUtf8.constData(), -1, SQLITE_TRANSIENT);
    while (sqlite3_step(s.stmt) == SQLITE_ROW) {
        const auto text = [&](int col) {
            return QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(s.stmt, col)));
        };
        NativeCacheEntry entry;
        entry.sizeBytes = sqlite3_column_int64(s.stmt, 1);
        entry.modifiedAt = sqlite3_column_int64(s.stmt, 2);
        entry.value = text(3);
        out.insert(text(0), entry);
    }
    return out;
}

bool NativeCache::putMany(const QString &kind, const QVector<QPair<QString, NativeCacheEntry>> &rows)
{
    if (!m_db || rows.isEmpty())
        return m_db != nullptr;
    if (!exec("BEGIN IMMEDIATE"))
        return false;
    Stmt s;
    if (sqlite3_prepare_v2(m_db,
            "INSERT OR REPLACE INTO cache (kind, path, size_bytes, modified_at, value) "
            "VALUES (?, ?, ?, ?, ?)", -1, &s.stmt, nullptr) != SQLITE_OK) {
        m_error = sqlite3_errmsg(m_db);
        exec("ROLLBACK");
        return false;
    }
    const QByteArray kindUtf8 = kind.toUtf8();
    for (const auto &row : rows) {
        sqlite3_reset(s.stmt);
        sqlite3_clear_bindings(s.stmt);
        const QByteArray path = row.first.toUtf8();
        const QByteArray value = row.second.value.toUtf8();
        sqlite3_bind_text(s.stmt, 1, kindUtf8.constData(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(s.stmt, 2, path.constData(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(s.stmt, 3, row.second.sizeBytes);
        sqlite3_bind_int64(s.stmt, 4, row.second.modifiedAt);
        sqlite3_bind_text(s.stmt, 5, value.constData(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(s.stmt) != SQLITE_DONE) {
            m_error = sqlite3_errmsg(m_db);
            exec("ROLLBACK");
            return false;
        }
    }
    return exec("COMMIT");
}

bool NativeCache::put(const QString &kind, const QString &path, const NativeCacheEntry &entry)
{
    return putMany(kind, {{path, entry}});
}
