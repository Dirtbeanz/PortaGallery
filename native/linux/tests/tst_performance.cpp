#include "gridlayout.h"

#include <QDate>
#include <QDateTime>
#include <QElapsedTimer>
#include <QSet>
#include <QTime>
#include <QtTest>
#include <cmath>

class TestPerformance : public QObject {
    Q_OBJECT

private slots:
    void largeLibraryLayoutAndScrollQueriesStayFast();
    void groupingAndSortingLargeLibraryStayFast();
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

QTEST_MAIN(TestPerformance)
#include "tst_performance.moc"
