#include "librarymodel.h"

#include <QDir>
#include <QtConcurrent>
#include <algorithm>

namespace {

QString normalizedRoot(const QString &root)
{
    if (root.isEmpty())
        return {};
    return QDir::cleanPath(QFileInfo(root).absoluteFilePath());
}

} // namespace

LibraryModel::LibraryModel(Database *db, ScanFunction scan, QObject *parent)
    : QObject(parent), m_db(db), m_scan(std::move(scan))
{
    if (!m_scan) {
        m_scan = [](const QString &root, bool showHidden) {
            return Scanner(showHidden).scan(root);
        };
    }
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
    QVector<PhotoItem> cached;
    if (m_db && m_db->isOpen())
        cached = cachedPhotosForRoot(m_db->loadPhotoCache(), root);
    const bool hadPhotos = !m_photos.isEmpty();
    m_photos = cached;
    startScan(root, showHidden);
    if (!cached.isEmpty() || hadPhotos)
        emit photosChanged(m_photos);
}

void LibraryModel::rescan(const QString &root, bool showHidden)
{
    m_photos.clear();
    startScan(root, showHidden);
}

void LibraryModel::loadCached(const QString &root)
{
    QVector<PhotoItem> cached;
    if (m_db && m_db->isOpen())
        cached = cachedPhotosForRoot(m_db->loadPhotoCache(), root);
    m_photos = cached;
    emit photosChanged(m_photos);
}

void LibraryModel::startScan(const QString &root, bool showHidden)
{
    m_scanning = true;
    emit scanningChanged(true);
    // A member watcher stops watching the old scan when a new one starts.
    m_watcher.setFuture(QtConcurrent::run([scan = m_scan, root, showHidden] {
        return scan(root, showHidden);
    }));
}

void LibraryModel::onScanFinished()
{
    if (!m_watcher.isFinished())
        return;
    const QVector<PhotoItem> scanned = m_watcher.result();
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
