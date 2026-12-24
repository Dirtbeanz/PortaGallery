#pragma once

#include "database.h"
#include "nativecache.h"
#include "scanner.h"

#include <QFutureWatcher>
#include <QObject>
#include <functional>

/**
 * Photo list model: cached startup from SQLite, then background rescan.
 * Keeps the latest scan only, so an older scan cannot replace newer results.
 */
class LibraryModel : public QObject {
    Q_OBJECT

public:
    using ScanFunction = std::function<QVector<PhotoItem>(const QString &root, bool showHidden)>;

    explicit LibraryModel(Database *db, ScanFunction scan = {}, QObject *parent = nullptr,
                          NativeCache *nativeCache = nullptr);
    ~LibraryModel() override;

    QVector<PhotoItem> photos() const { return m_photos; }
    bool isScanning() const { return m_scanning; }

    /** Show cached rows under [root] at once, then start a background rescan. */
    void loadCachedAndRescan(const QString &root, bool showHidden);
    /** Start a background rescan. Clear the current photo list first. */
    void rescan(const QString &root, bool showHidden);
    /** Show only the cached rows under [root], without scanning. */
    void loadCached(const QString &root);

    static PhotoItem photoFromCache(const CachedPhoto &row);
    static CachedPhoto cachedFromPhoto(const PhotoItem &item);
    /** Cached rows under [root], sorted like the scanner (modified desc, path). */
    static QVector<PhotoItem> cachedPhotosForRoot(const QVector<CachedPhoto> &rows, const QString &root);
    /** Replace the date taken of each photo that has an override. */
    static void applyDateOverrides(QVector<PhotoItem> &photos, const QMap<QString, qint64> &overrides);

signals:
    void photosChanged(const QVector<PhotoItem> &photos);
    void scanningChanged(bool scanning);

private:
    void startScan(const QString &root, bool showHidden, const QVector<CachedPhoto> &cachedRows);
    void onScanFinished();

    Database *m_db = nullptr;
    ScanFunction m_scan;
    NativeCache *m_nativeCache = nullptr;
    std::shared_ptr<QVector<QPair<QString, NativeCacheEntry>>> m_pendingGpsRows;
    QFutureWatcher<QVector<PhotoItem>> m_watcher;
    QVector<PhotoItem> m_photos;
    bool m_scanning = false;
};
