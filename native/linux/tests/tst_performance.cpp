#include "gps.h"
#include "gridlayout.h"
#include "mapclusters.h"
#include "mapprojection.h"
#include "nativecache.h"
#include "testdata.h"

#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QTemporaryDir>
#include <QTime>
#include <QtTest>
#include <algorithm>
#include <cmath>

class TestPerformance : public QObject {
    Q_OBJECT

private slots:
    void largeLibraryLayoutAndScrollQueriesStayFast();
    void groupingAndSortingLargeLibraryStayFast();
    void mapClusteringLargeLibraryStaysFast();
    void cachedGpsPointsLoadFasterThanColdReads();
};

static QVector<PhotoItem> makeLibrary(int count)
{
    QVector<PhotoItem> photos;
    photos.reserve(count);
    const qint64 start = QDateTime(QDate(2015, 1, 1), QTime(8, 0)).toMSecsSinceEpoch();
    for (int i = 0; i < count; i++) {
        PhotoItem item;
        item.path = QStringLiteral("/library/%1/IMG_%2.jpg").arg(i / 500).arg(i, 6, 10, QLatin1Char('0'));
        item.name = QStringLiteral("IMG_%1.jpg").arg(i, 6, 10, QLatin1Char('0'));
        item.album = QStringLiteral("%1").arg(i / 500);
        item.sizeBytes = 2'000'000 + (i % 97) * 13;
        item.modifiedAtMs = start + qint64(i) * 4 * 60 * 60 * 1000;
        item.dateTakenMs = item.modifiedAtMs;
        item.aspectRatio = (i % 5 == 0) ? 0.75 : ((i % 7 == 0) ? 1.5 : 1.0);
        photos.push_back(item);
    }
    return photos;
}

void TestPerformance::largeLibraryLayoutAndScrollQueriesStayFast()
{
    constexpr int Count = 18540;
    const QVector<PhotoItem> photos = makeLibrary(Count);
    QCOMPARE(photos.size(), Count);

    const SortMode mode;
    QVector<DateSection> sections;
    QElapsedTimer timer;
    timer.start();
    sections = DateGrouper::buildSections(photos, mode, 3);
    const qint64 groupMs = timer.elapsed();
    QVERIFY(!sections.isEmpty());

    for (int zoom = ZoomLevels::Min; zoom <= ZoomLevels::Max; zoom++) {
        const double rowHeight = ZoomLevels::rowHeight(zoom, 1100.0);
        timer.restart();
        const GridLayout layout = JustifiedLayout::build(
            sections, 1100.0, rowHeight, [](const PhotoItem &p) { return p.aspectRatio; });
        const qint64 layoutMs = timer.elapsed();
        qInfo("perf layout zoom=%d photos=%d entries=%d rowHeight=%.1f ms=%lld",
              zoom, Count, int(layout.entries.size()), rowHeight, layoutMs);
        QVERIFY(layout.entries.size() >= int(sections.size()) * 2);
        QVERIFY(layoutMs < 1500);
        // Spot check: all entries are sorted and end within totalHeight.
        for (int i = 0; i < layout.entries.size(); i++) {
            QVERIFY(layout.entries[i].start >= 0.0);
            QVERIFY(layout.entries[i].start + layout.entries[i].height <= layout.totalHeight + 0.001);
            if (i > 0)
                QVERIFY(layout.entries[i].start >= layout.entries[i - 1].start);
        }
    }
    qInfo("perf group day-zoom photos=%d sections=%d ms=%lld", Count, int(sections.size()), groupMs);
    QVERIFY(groupMs < 1500);

    const GridLayout layout = JustifiedLayout::build(
        sections, 1100.0, ZoomLevels::rowHeight(3, 1100.0),
        [](const PhotoItem &p) { return p.aspectRatio; });
    const double maxScroll = std::max(0.0, layout.totalHeight - 700.0);

    // Pseudo-random scroll offsets hit the whole timeline, including the end.
    QVector<double> offsets;
    offsets.reserve(20000);
    quint64 state = 0x9e3779b97f4a7c15ULL;
    for (int i = 0; i < 20000; i++) {
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        const double unit = double((state >> 11) & ((1ULL << 53) - 1)) / double(1ULL << 53);
        offsets.push_back(unit * maxScroll);
    }

    int requestedPhotos = 0;
    QSet<QString> requestedPaths;
    timer.restart();
    for (int i = 0; i < offsets.size(); i++) {
        const VisibleItemsPlanner::EntryRange range =
            VisibleItemsPlanner::visibleEntryRange(layout, offsets[i], 700.0, 180.0);
        if (i < 100) {
            if (!range.isValid())
                continue;
            const QVector<PhotoItem> visible =
                VisibleItemsPlanner::photosForEntries(layout, range.first, range.last);
            requestedPhotos += visible.size();
            for (const PhotoItem &p : visible)
                requestedPaths.insert(p.path);
            QVERIFY(visible.size() < 120);
        } else if (range.isValid()) {
            QVERIFY(range.last - range.first < 30);
            QVERIFY(range.first >= 0 && range.last < layout.entries.size());
        }
    }
    const qint64 visibleMs = timer.elapsed();
    qInfo("perf visible-range queries=20000 ms=%lld avgUs=%.3f photosHundredScans=%d unique=%d",
          visibleMs, double(visibleMs) * 1000.0 / 20000.0, requestedPhotos,
          int(requestedPaths.size()));
    QVERIFY(visibleMs < 500);
    QVERIFY(requestedPhotos > 0);
    QVERIFY(requestedPaths.size() < 5000);

    timer.restart();
    int lastSection = -1;
    for (int i = 0; i < 20000; i++) {
        const double offset = offsets[i % offsets.size()];
        lastSection = DateIndicator::activeSectionIndex(layout, offset, 700.0);
        if (i % 2 == 0)
            DateIndicator::activeLabel(layout, sections, offset, 700.0);
        QVERIFY(lastSection >= 0 && lastSection < sections.size());
    }
    const qint64 indicatorMs = timer.elapsed();
    qInfo("perf date-indicator queries=20000 ms=%lld avgUs=%.3f lastSection=%d",
          indicatorMs, double(indicatorMs) * 1000.0 / 20000.0, lastSection);
    QVERIFY(indicatorMs < 500);

    timer.restart();
    int restoredCount = 0;
    for (int i = 0; i < 5000; i++) {
        const auto anchor = GridAnchor::capture(layout, sections, offsets[i]);
        QVERIFY(anchor.has_value());
        const auto restored = GridAnchor::restoreOffset(layout, sections, *anchor);
        QVERIFY(restored.has_value());
        QVERIFY(*restored >= 0.0 && *restored <= layout.totalHeight + 1.0);
        restoredCount++;
    }
    const qint64 anchorMs = timer.elapsed();
    qInfo("perf anchor capture+restore pairs=5000 ms=%lld avgUs=%.3f restored=%d",
          anchorMs, double(anchorMs) * 1000.0 / 5000.0, restoredCount);
    QVERIFY(anchorMs < 1000);
}

void TestPerformance::groupingAndSortingLargeLibraryStayFast()
{
    constexpr int Count = 18540;
    const QVector<PhotoItem> photos = makeLibrary(Count);
    const QVector<SortMode> modes = {
        SortMode{SortField::DateTaken, SortOrder::Descending},
        SortMode{SortField::Name, SortOrder::Ascending},
        SortMode{SortField::Size, SortOrder::Descending},
    };
    for (const SortMode &mode : modes) {
        QElapsedTimer timer;
        timer.start();
        const QVector<PhotoItem> sorted = PhotoSorter::sort(photos, mode);
        const qint64 sortMs = timer.elapsed();
        QVector<qint64> groupMs;
        qint64 totalGroupMs = 0;
        for (int zoom = ZoomLevels::Min; zoom <= ZoomLevels::Max; zoom++) {
            timer.restart();
            const QVector<DateSection> sections = DateGrouper::buildSections(sorted, mode, zoom);
            const qint64 ms = timer.elapsed();
            groupMs.push_back(ms);
            totalGroupMs += ms;
            QVERIFY(!sections.isEmpty());
            QVERIFY(ms < 1500);
        }
        qInfo("perf sort field=%d order=%d ms=%lld groupAllZoomsMs=%lld",
              int(mode.field), int(mode.order), sortMs, totalGroupMs);
        QVERIFY(sortMs < 1000);
        QVERIFY(totalGroupMs < 4000);
    }
}

void TestPerformance::mapClusteringLargeLibraryStaysFast()
{
    constexpr int Count = 18540;
    const QVector<PhotoItem> photos = makeLibrary(Count);
    QVector<MapPhoto> points;
    points.reserve(Count);
    for (int i = 0; i < Count; i++) {
        const double lat = -70.0 + double((i * 37) % 14000) / 100.0;
        const double lon = -179.0 + double((i * 91) % 35800) / 100.0;
        points.push_back(MapPhoto(photos[i], lat, lon));
    }

    QElapsedTimer timer;
    timer.start();
    int totalClusters = 0;
    for (int i = 0; i < 50; i++) {
        const GeoCoord center{48.0 + (i % 5) * 0.05, 2.0 + i * 0.05};
        const QVector<MapCluster> clusters =
            MapClusters::build(points, center, 10.0, 1100.0, 700.0);
        totalClusters += clusters.size();
        QVERIFY(!clusters.isEmpty());
    }
    const double avgMs = double(timer.nsecsElapsed()) / 1e6 / 50.0;
    qInfo("perf map clusters points=%d builds=50 avgMs=%.3f totalClusters=%d",
          Count, avgMs, totalClusters);
    QVERIFY(totalClusters > 0);
    QVERIFY(avgMs < 50.0);
}

void TestPerformance::cachedGpsPointsLoadFasterThanColdReads()
{
    constexpr int Count = 1500;
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QByteArray jpeg = TestData::buildJpegHeader(TestData::gpsTiff(), 300, 200);
    QVector<PhotoItem> photos;
    photos.reserve(Count);
    for (int i = 0; i < Count; i++) {
        const QString folder = QDir(temp.path()).filePath(
            QStringLiteral("folder_%1").arg(i / 100, 2, 10, QLatin1Char('0')));
        if (i % 100 == 0)
            QDir().mkpath(folder);
        PhotoItem item;
        item.path = QDir(folder).filePath(
            QStringLiteral("IMG_%1.jpg").arg(i, 4, 10, QLatin1Char('0')));
        item.name = QFileInfo(item.path).fileName();
        item.sizeBytes = jpeg.size();
        item.modifiedAtMs = 1000 + i;
        QFile file(item.path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(jpeg), qint64(jpeg.size()));
        file.close();
        photos.push_back(item);
    }
    std::sort(photos.begin(), photos.end(), [](const PhotoItem &a, const PhotoItem &b) {
        return a.path < b.path;
    });

    const QString cachePath = QDir(temp.path()).filePath(QStringLiteral("native_cache.db"));
    NativeCache cache;
    QVERIFY(cache.open(cachePath));
    QVector<QPair<QString, NativeCacheEntry>> rows;
    rows.reserve(Count);
    QVector<MapPhoto> coldPoints;
    coldPoints.reserve(Count);
    QElapsedTimer timer;
    timer.start();
    qint64 first16Ns = 0;
    for (int i = 0; i < Count; i++) {
        const auto geo = Gps::read(photos[i].path);
        NativeCacheEntry entry;
        entry.sizeBytes = photos[i].sizeBytes;
        entry.modifiedAt = photos[i].modifiedAtMs;
        entry.value = Gps::encode(geo);
        rows.push_back({photos[i].path, entry});
        if (geo)
            coldPoints.push_back(MapPhoto(photos[i], geo->lat, geo->lon));
        if (i == 15)
            first16Ns = timer.nsecsElapsed();
    }
    const qint64 coldReadNs = timer.nsecsElapsed();
    timer.restart();
    QVERIFY(cache.putMany(QStringLiteral("gps"), rows));
    const qint64 cacheWriteNs = timer.nsecsElapsed();
    QCOMPARE(int(coldPoints.size()), Count);
    cache.close();

    // Simulate a later map open: a new cache object loads rows from disk.
    NativeCache reopened;
    QVERIFY(reopened.open(cachePath));
    timer.restart();
    const QHash<QString, NativeCacheEntry> cached = reopened.load(QStringLiteral("gps"));
    QVector<MapPhoto> warmPoints;
    warmPoints.reserve(Count);
    for (const PhotoItem &photo : photos) {
        const auto it = cached.constFind(photo.path);
        if (it == cached.cend() || it->sizeBytes != photo.sizeBytes ||
            it->modifiedAt != photo.modifiedAtMs) {
            continue;
        }
        const auto geo = Gps::decode(it->value);
        if (geo)
            warmPoints.push_back(MapPhoto(photo, geo->lat, geo->lon));
    }
    const qint64 warmLoadNs = timer.nsecsElapsed();
    QCOMPARE(int(warmPoints.size()), Count);
    qInfo("perf map gps files=%d coldReadMs=%.3f first16Ms=%.3f cacheWriteMs=%.3f "
          "warmCacheLoadMs=%.3f warmSpeedup=%.1fx firstBatchSpeedup=%.1fx",
          Count, double(coldReadNs) / 1e6, double(first16Ns) / 1e6,
          double(cacheWriteNs) / 1e6, double(warmLoadNs) / 1e6,
          double(coldReadNs) / double(qMax<qint64>(1, warmLoadNs)),
          double(coldReadNs) / double(qMax<qint64>(1, first16Ns)));
    // Cached loads do no photo file opens. The first markers arrive much sooner.
    QVERIFY(warmLoadNs < coldReadNs);
    QVERIFY(first16Ns * 2 < coldReadNs);
    reopened.close();
}

QTEST_MAIN(TestPerformance)
#include "tst_performance.moc"
