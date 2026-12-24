#include "librarymodel.h"

#include <QDir>
#include <QtConcurrent>
#include <algorithm>
#include <cmath>

namespace {

constexpr int PhotoCacheVersion = 2;

QString normalizedRoot(const QString &root)
{
    if (root.isEmpty())
        return {};
    return QDir::cleanPath(QFileInfo(root).absoluteFilePath());
}

} // namespace

LibraryModel::LibraryModel(Database *db, ScanFunction scan, QObject *parent,
                           NativeCache *nativeCache)
    : QObject(parent), m_db(db), m_scan(std::move(scan)), m_nativeCache(nativeCache)
{
    connect(&m_watcher, &QFutureWatcher<QVector<PhotoItem>>::finished,
            this, &LibraryModel::onScanFinished);
}

LibraryModel::~LibraryModel()
{
    if (m_watcher.isRunning())
        m_watcher.waitForFinished();
}

PhotoItem LibraryModel::photoFromCache(const CachedPhoto &row)
{
    PhotoItem item;
    item.path = row.path;
    item.name = row.name;
    item.album = row.album;
    item.sizeBytes = row.sizeBytes;
    item.modifiedAtMs = row.modifiedAt;
    item.isVideo = row.isVideo;
    item.aspectRatio = row.aspectRatio;
    // A cached 1.0 can mean "unknown" for formats without a size reader, so
    // only a non-square cached value counts as known metadata.
    item.aspectRatioKnown = !row.isVideo && std::isfinite(row.aspectRatio) &&
                            row.aspectRatio > 0.0 && row.aspectRatio != 1.0;
    item.dateTakenMs = row.dateTaken;
    return item;
}

CachedPhoto LibraryModel::cachedFromPhoto(const PhotoItem &item)
{
    CachedPhoto row;
    row.path = item.path;
    row.name = item.name;
    row.album = item.album;
    row.sizeBytes = item.sizeBytes;
    row.modifiedAt = item.modifiedAtMs;
    row.isVideo = item.isVideo;
    row.aspectRatio = item.aspectRatio;
    row.dateTaken = item.dateTakenMs;
    row.ratioVersion = PhotoCacheVersion;
    row.dateVersion = PhotoCacheVersion;
    return row;
}

QVector<PhotoItem> LibraryModel::cachedPhotosForRoot(const QVector<CachedPhoto> &rows, const QString &root)
{
    const QString base = normalizedRoot(root);
    if (base.isEmpty())
        return {};
    const QString prefix = base == QLatin1String("/") ? base : base + QLatin1Char('/');
    QVector<PhotoItem> out;
    for (const CachedPhoto &row : rows) {
        if (row.path == base || row.path.startsWith(prefix))
            out.push_back(photoFromCache(row));
    }
    std::sort(out.begin(), out.end(), [](const PhotoItem &a, const PhotoItem &b) {
        if (a.modifiedAtMs != b.modifiedAtMs)
            return a.modifiedAtMs > b.modifiedAtMs;
        return a.path < b.path;
    });
    return out;
}

void LibraryModel::applyDateOverrides(QVector<PhotoItem> &photos, const QMap<QString, qint64> &overrides)
{
    for (PhotoItem &item : photos) {
        const auto it = overrides.constFind(item.path);
        if (it != overrides.constEnd())
            item.dateTakenMs = *it;
    }
}

void LibraryModel::loadCachedAndRescan(const QString &root, bool showHidden)
{
    QVector<CachedPhoto> cachedRows;
    if (m_db && m_db->isOpen())
        cachedRows = m_db->loadPhotoCache();
    const QVector<PhotoItem> cached = cachedPhotosForRoot(cachedRows, root);
    const bool hadPhotos = !m_photos.isEmpty();
    m_photos = cached;
    startScan(root, showHidden, cachedRows);
    if (!cached.isEmpty() || hadPhotos)
        emit photosChanged(m_photos);
}

void LibraryModel::rescan(const QString &root, bool showHidden)
{
    QVector<CachedPhoto> cachedRows;
    if (m_db && m_db->isOpen())
        cachedRows = m_db->loadPhotoCache();
    m_photos.clear();
    startScan(root, showHidden, cachedRows);
}

void LibraryModel::loadCached(const QString &root)
{
    QVector<PhotoItem> cached;
    if (m_db && m_db->isOpen())
        cached = cachedPhotosForRoot(m_db->loadPhotoCache(), root);
    m_photos = cached;
    emit photosChanged(m_photos);
}

void LibraryModel::startScan(const QString &root, bool showHidden,
                             const QVector<CachedPhoto> &cachedRows)
{
    m_scanning = true;
    emit scanningChanged(true);
    QHash<QString, PhotoItem> cached;
    cached.reserve(cachedRows.size());
    for (const CachedPhoto &row : cachedRows)
        cached.insert(row.path, photoFromCache(row));
    auto gpsRows = std::make_shared<QVector<QPair<QString, NativeCacheEntry>>>();
    m_pendingGpsRows = gpsRows;
    NativeCache *native = m_nativeCache;
    const bool collectGps = native && native->isOpen();
    // A member watcher stops watching the old scan when a new one starts.
    m_watcher.setFuture(QtConcurrent::run([scan = m_scan, root, showHidden,
                                           cached = std::move(cached), collectGps, gpsRows] {
        if (scan)
            return scan(root, showHidden);
        Scanner scanner(showHidden);
        Scanner::GpsCallback onGps;
        if (collectGps) {
            onGps = [gpsRows](const PhotoItem &item, const std::optional<GeoPoint> &gps) {
                NativeCacheEntry entry;
                entry.sizeBytes = item.sizeBytes;
                entry.modifiedAt = item.modifiedAtMs;
                entry.value = Gps::encode(gps);
                gpsRows->push_back({item.path, entry});
            };
        }
        return scanner.scan(root, cached, onGps);
    }));
}

void LibraryModel::onScanFinished()
{
    if (!m_watcher.isFinished())
        return;
    const QVector<PhotoItem> scanned = m_watcher.result();
    if (m_nativeCache && m_nativeCache->isOpen() && m_pendingGpsRows &&
        !m_pendingGpsRows->isEmpty()) {
        m_nativeCache->putMany(QStringLiteral("gps"), *m_pendingGpsRows);
    }
    if (m_pendingGpsRows)
        m_pendingGpsRows->clear();
    if (m_db && m_db->isOpen()) {
        QVector<CachedPhoto> rows;
        rows.reserve(scanned.size());
        for (const PhotoItem &item : scanned)
            rows.push_back(cachedFromPhoto(item));
        m_db->savePhotoCache(rows);
    }
    m_photos = scanned;
    m_scanning = false;
    emit photosChanged(m_photos);
    emit scanningChanged(false);
}
