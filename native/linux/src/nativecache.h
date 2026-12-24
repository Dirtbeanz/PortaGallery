#pragma once

#include <QHash>
#include <QPair>
#include <QString>
#include <QVector>

struct sqlite3;

/** One native-only cache row, keyed by kind and path. */
struct NativeCacheEntry {
    qint64 sizeBytes = 0;
    qint64 modifiedAt = 0;
    QString value;
};

/**
 * Native-only sidecar cache for values that are not part of the shared v9
 * schema: GPS points and duplicate file signatures. It lives in its own
 * SQLite file so photo_gallery.db keeps the exact Flutter schema.
 * Rows are valid only while size and modified time match.
 */
class NativeCache {
public:
    NativeCache() = default;
    ~NativeCache();
    NativeCache(const NativeCache &) = delete;
    NativeCache &operator=(const NativeCache &) = delete;

    bool open(const QString &path);
    void close();
    bool isOpen() const;
    QString lastError() const { return m_error; }

    /** Rows for one kind, keyed by file path. */
    QHash<QString, NativeCacheEntry> load(const QString &kind) const;
    bool put(const QString &kind, const QString &path, const NativeCacheEntry &entry);
    bool putMany(const QString &kind, const QVector<QPair<QString, NativeCacheEntry>> &rows);

private:
    bool exec(const char *sql);

    sqlite3 *m_db = nullptr;
    mutable QString m_error;
};
