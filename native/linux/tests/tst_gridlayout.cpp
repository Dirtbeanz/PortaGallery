#include "gridlayout.h"

#include <QDate>
#include <QDateTime>
#include <QSet>
#include <QTime>
#include <QtTest>
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

class TestGridLayout : public QObject {
    Q_OBJECT

private slots:
    void zoomLevelsClampAndScaleByWidth();
    void zoomLevelsGrowWithEachLevel();
    void defaultSortModeAndLabels();
    void effectiveDateFallsBackToModifiedTime();
    void sortsByNameCaseInsensitive();
    void sortsByModifiedTime();
    void dateTakenSortFallsBackToModifiedTime();
    void sortsBySizeAndKeepsInputOrderForTies();
    void dateKeysChangeWithZoomLevel();
    void groupsByYearMonthAndDayWithMatchingLabels();
    void dateTakenGroupingFallsBackToModifiedTime();
    void datedAndUndatedPhotosShareGroupsByEffectiveDate();
    void nonDateSortGroupsByModifiedTimeAndKeepsSortOrder();
    void emptyListMakesNoSections();
    void labelsMatchFallbacksAndWeekdays();
    void allZoomsKeepEqualRowHeightsAndNaturalTileRatios();
    void wrapsRowsWhenNextTileWouldOverflow();
    void lastRowIsNotStretched();
    void veryWideImageIsCappedAtAvailableWidth();
    void invalidRatiosFallBackToSquare();
    void emptyPhotosMakeNoRows();
    void narrowWidthDoesNotCrash();
    void buildPlacesHeadersAndRowsInTimelineOrder();
    void buildEmptySectionsHasNoEntries();
    void displayRatioSwapsOnOddTurns();
    void timelineBinarySearchFindsEntriesAndGaps();
    void dateIndicatorTracksViewportCenter();
    void dateIndicatorIsMissingForEmptyLayout();
    void dateIndicatorHandlesRowAndHeaderEntries();
    void gridAnchorKeepsTimelineRegionVisible();
    void gridAnchorOnHeaderUsesFirstPhotoOfSection();
    void gridAnchorReturnsNullWhenNothingMatches();
    void gridAnchorWorksWithMultipleRowsPerSection();
    void gridAnchorFallsBackToNextPhotoWhenAnchorIsGone();
    void gridAnchorRoundTripsAtTopAndHeader();
    void gridAnchorLargeDeleteUsesSectionFallback();
    void largeTimelineOnlyRequestsNearbyThumbnails();
    void visibleEntryRangeIsEmptyForEmptyLayout();
    void photosForEntriesSkipsHeadersAndClampsRange();
    void visibleEntryRangeUsesInclusiveEdgesAndMargin();
};

static PhotoItem photo(const QString &name, double ratio = 1.0, qint64 modified = 1000,
                       std::optional<qint64> taken = std::nullopt, bool video = false,
                       qint64 size = 10)
{
    PhotoItem item;
    item.path = QStringLiteral("/fixture/%1").arg(name);
    item.name = name;
    item.album = QString();
    item.sizeBytes = size;
    item.modifiedAtMs = modified;
    item.isVideo = video;
    item.dateTakenMs = taken;
    item.aspectRatio = ratio;
    return item;
}

static QStringList names(const QVector<PhotoItem> &items)
{
    QStringList out;
    for (const PhotoItem &item : items)
        out << item.name;
    return out;
}

static QStringList headers(const QVector<DateSection> &sections)
{
    QStringList out;
    for (const DateSection &section : sections)
        out << section.header;
    return out;
}

static qint64 millis(int y, int m, int d, int h = 12, int min = 0)
{
    return QDateTime(QDate(y, m, d), QTime(h, min)).toMSecsSinceEpoch();
}

void TestGridLayout::zoomLevelsClampAndScaleByWidth()
{
    QCOMPARE(ZoomLevels::clamp(-5), 0);
    QCOMPARE(ZoomLevels::clamp(0), 0);
    QCOMPARE(ZoomLevels::clamp(3), 3);
    QCOMPARE(ZoomLevels::clamp(4), 4);
    QCOMPARE(ZoomLevels::clamp(99), 4);
    QCOMPARE(ZoomLevels::Default, 2);
    QCOMPARE(ZoomLevels::Min, 0);
    QCOMPARE(ZoomLevels::Max, 4);

    const double phone[5] = {21.0, 33.6, 50.4, 81.2, 140.0};
    const double tablet[5] = {25.5, 40.8, 61.2, 98.6, 170.0};
    const double desktop[5] = {30.0, 48.0, 72.0, 116.0, 200.0};
    for (int zoom = 0; zoom <= 4; zoom++) {
        QVERIFY(qAbs(ZoomLevels::rowHeight(zoom, 400.0) - phone[zoom]) < 0.001);
        QVERIFY(qAbs(ZoomLevels::rowHeight(zoom, 700.0) - tablet[zoom]) < 0.001);
        QVERIFY(qAbs(ZoomLevels::rowHeight(zoom, 1000.0) - desktop[zoom]) < 0.001);
    }
    QVERIFY(qAbs(ZoomLevels::rowHeight(0, 599.9) - 21.0) < 0.01);
    QVERIFY(qAbs(ZoomLevels::rowHeight(0, 600.0) - 25.5) < 0.01);
    QVERIFY(qAbs(ZoomLevels::rowHeight(0, 900.0) - 30.0) < 0.01);
}

void TestGridLayout::zoomLevelsGrowWithEachLevel()
{
    for (double width : {400.0, 700.0, 1000.0}) {
        double previous = 0.0;
        for (int zoom = 0; zoom <= ZoomLevels::Max; zoom++) {
            const double height = ZoomLevels::rowHeight(zoom, width);
            QVERIFY(height > previous);
            previous = height;
        }
    }
    // The top two levels are far apart so the close-up is clearly larger.
    QVERIFY(ZoomLevels::rowHeight(4, 1000.0) / ZoomLevels::rowHeight(3, 1000.0) > 1.5);
    QVERIFY(ZoomLevels::rowHeight(0, 1000.0) / ZoomLevels::rowHeight(1, 1000.0) < 0.7);
}

void TestGridLayout::defaultSortModeAndLabels()
{
    QVERIFY(SortMode() == (SortMode{SortField::DateTaken, SortOrder::Descending}));
    QCOMPARE(SortMode().label(), QStringLiteral("Date taken ↓"));
    QCOMPARE((SortMode{SortField::Name, SortOrder::Ascending}).label(), QStringLiteral("Name ↑"));
    QCOMPARE((SortMode{SortField::DateModified, SortOrder::Descending}).label(),
             QStringLiteral("Date modified ↓"));
    QCOMPARE((SortMode{SortField::Size, SortOrder::Ascending}).label(), QStringLiteral("Size ↑"));
}

void TestGridLayout::effectiveDateFallsBackToModifiedTime()
{
    QCOMPARE(PhotoDates::effectiveDateTakenMs(photo(QStringLiteral("dated.jpg"), 1.0, 500, 900)), 900);
    QCOMPARE(PhotoDates::effectiveDateTakenMs(photo(QStringLiteral("undated.jpg"), 1.0, 700, std::nullopt)), 700);
}

void TestGridLayout::sortsByNameCaseInsensitive()
{
    const QVector<PhotoItem> input = {photo(QStringLiteral("banana.jpg")),
                                      photo(QStringLiteral("Apple.jpg")),
                                      photo(QStringLiteral("cherry.jpg"))};
    QCOMPARE(names(PhotoSorter::sort(input, {SortField::Name, SortOrder::Ascending})),
             QStringList({"Apple.jpg", "banana.jpg", "cherry.jpg"}));
    QCOMPARE(names(PhotoSorter::sort(input, {SortField::Name, SortOrder::Descending})),
             QStringList({"cherry.jpg", "banana.jpg", "Apple.jpg"}));
}

void TestGridLayout::sortsByModifiedTime()
{
    const QVector<PhotoItem> input = {photo(QStringLiteral("a.jpg"), 1.0, 300),
                                      photo(QStringLiteral("b.jpg"), 1.0, 100),
                                      photo(QStringLiteral("c.jpg"), 1.0, 200)};
    QCOMPARE(names(PhotoSorter::sort(input, {SortField::DateModified, SortOrder::Ascending})),
             QStringList({"b.jpg", "c.jpg", "a.jpg"}));
    QCOMPARE(names(PhotoSorter::sort(input, {SortField::DateModified, SortOrder::Descending})),
             QStringList({"a.jpg", "c.jpg", "b.jpg"}));
}

void TestGridLayout::dateTakenSortFallsBackToModifiedTime()
{
    const QVector<PhotoItem> input = {photo(QStringLiteral("no-date.jpg"), 1.0, 200, std::nullopt),
                                      photo(QStringLiteral("new.jpg"), 1.0, 50, 300),
                                      photo(QStringLiteral("old.jpg"), 1.0, 400, 100)};
    QCOMPARE(names(PhotoSorter::sort(input, {SortField::DateTaken, SortOrder::Ascending})),
             QStringList({"old.jpg", "no-date.jpg", "new.jpg"}));
    QCOMPARE(names(PhotoSorter::sort(input, {SortField::DateTaken, SortOrder::Descending})),
             QStringList({"new.jpg", "no-date.jpg", "old.jpg"}));
}

void TestGridLayout::sortsBySizeAndKeepsInputOrderForTies()
{
    const QVector<PhotoItem> input = {photo(QStringLiteral("a.jpg"), 1.0, 1000, std::nullopt, false, 500),
                                      photo(QStringLiteral("b.jpg"), 1.0, 1000, std::nullopt, false, 100),
                                      photo(QStringLiteral("c.jpg"), 1.0, 1000, std::nullopt, false, 500)};
    QCOMPARE(names(PhotoSorter::sort(input, {SortField::Size, SortOrder::Ascending})),
             QStringList({"b.jpg", "a.jpg", "c.jpg"}));
    QCOMPARE(names(PhotoSorter::sort(input, {SortField::Size, SortOrder::Descending})),
             QStringList({"a.jpg", "c.jpg", "b.jpg"}));
}

void TestGridLayout::dateKeysChangeWithZoomLevel()
{
    const qint64 ms = millis(2024, 3, 4);
    QCOMPARE(DateGrouper::groupLevel(0), 0);
    QCOMPARE(DateGrouper::groupLevel(1), 0);
    QCOMPARE(DateGrouper::groupLevel(2), 1);
    QCOMPARE(DateGrouper::groupLevel(3), 2);
    QCOMPARE(DateGrouper::groupLevel(4), 2);
    QCOMPARE(DateGrouper::dateKey(ms, 0), QStringLiteral("2024"));
    QCOMPARE(DateGrouper::dateKey(ms, -1), QStringLiteral("2024"));
    QCOMPARE(DateGrouper::dateKey(ms, 1), QStringLiteral("2024"));
    QCOMPARE(DateGrouper::dateKey(ms, 2), QStringLiteral("2024-03"));
    QCOMPARE(DateGrouper::dateKey(ms, 3), QStringLiteral("2024-03-04"));
    QCOMPARE(DateGrouper::dateKey(ms, 4), QStringLiteral("2024-03-04"));
}

void TestGridLayout::groupsByYearMonthAndDayWithMatchingLabels()
{
    const QVector<PhotoItem> photos = {
        photo(QStringLiteral("a.jpg"), 1.0, 10, millis(2024, 3, 4)),
        photo(QStringLiteral("b.jpg"), 1.0, 10, millis(2024, 3, 5)),
        photo(QStringLiteral("c.jpg"), 1.0, 10, millis(2023, 12, 31)),
    };
    const SortMode mode{SortField::DateTaken, SortOrder::Descending};

    for (int zoom : {0, 1}) {
        const QVector<DateSection> byYear = DateGrouper::buildSections(photos, mode, zoom);
        QCOMPARE(headers(byYear), QStringList({"2024", "2023"}));
        QCOMPARE(names(byYear[0].photos), QStringList({"a.jpg", "b.jpg"}));
        QCOMPARE(names(byYear[1].photos), QStringList({"c.jpg"}));
    }

    const QVector<DateSection> byMonth = DateGrouper::buildSections(photos, mode, 2);
    QCOMPARE(headers(byMonth), QStringList({"March 2024", "December 2023"}));
    QCOMPARE(names(byMonth[0].photos), QStringList({"a.jpg", "b.jpg"}));

    for (int zoom : {3, 4}) {
        const QVector<DateSection> byDay = DateGrouper::buildSections(photos, mode, zoom);
        QCOMPARE(headers(byDay), QStringList({"Tuesday, March 5, 2024", "Monday, March 4, 2024",
                                              "Sunday, December 31, 2023"}));
        QCOMPARE(names(byDay[1].photos), QStringList({"a.jpg"}));
    }
}

void TestGridLayout::dateTakenGroupingFallsBackToModifiedTime()
{
    const QVector<PhotoItem> photos = {
        photo(QStringLiteral("taken.jpg"), 1.0, 1, millis(2024, 3, 4)),
        photo(QStringLiteral("undated.jpg"), 1.0, millis(2022, 1, 15)),
    };
    const QStringList descendingHeaders[5] = {
        {"2024", "2022"},
        {"2024", "2022"},
        {"March 2024", "January 2022"},
        {"Monday, March 4, 2024", "Saturday, January 15, 2022"},
        {"Monday, March 4, 2024", "Saturday, January 15, 2022"},
    };
    for (int zoom = 0; zoom <= ZoomLevels::Max; zoom++) {
        const QVector<DateSection> descending = DateGrouper::buildSections(
            photos, {SortField::DateTaken, SortOrder::Descending}, zoom);
        QCOMPARE(headers(descending), descendingHeaders[zoom]);
        QCOMPARE(names(descending[1].photos), QStringList({"undated.jpg"}));

        const QVector<DateSection> ascending = DateGrouper::buildSections(
            photos, {SortField::DateTaken, SortOrder::Ascending}, zoom);
        QStringList reversed = descendingHeaders[zoom];
        std::reverse(reversed.begin(), reversed.end());
        QCOMPARE(headers(ascending), reversed);
        QCOMPARE(names(ascending[0].photos), QStringList({"undated.jpg"}));
    }
}

void TestGridLayout::datedAndUndatedPhotosShareGroupsByEffectiveDate()
{
    const QVector<PhotoItem> photos = {
        photo(QStringLiteral("dated.jpg"), 1.0, millis(2021, 1, 1), millis(2024, 3, 4, 10)),
        photo(QStringLiteral("undated.jpg"), 1.0, millis(2024, 3, 4, 18)),
    };
    const QVector<DateSection> sections =
        DateGrouper::buildSections(photos, {SortField::DateTaken, SortOrder::Descending}, 3);
    QCOMPARE(sections.size(), 1);
    QCOMPARE(sections[0].header, QStringLiteral("Monday, March 4, 2024"));
    QCOMPARE(names(sections[0].photos), QStringList({"dated.jpg", "undated.jpg"}));
}

void TestGridLayout::nonDateSortGroupsByModifiedTimeAndKeepsSortOrder()
{
    const QVector<PhotoItem> photos = {
        photo(QStringLiteral("b.jpg"), 1.0, millis(2024, 3, 4), millis(2019, 1, 1)),
        photo(QStringLiteral("a.jpg"), 1.0, millis(2022, 1, 15), millis(2018, 1, 1)),
    };
    const QVector<PhotoItem> sorted = PhotoSorter::sort(photos, {SortField::Name, SortOrder::Ascending});
    QCOMPARE(names(sorted), QStringList({"a.jpg", "b.jpg"}));

    const QVector<DateSection> sections =
        DateGrouper::buildSections(sorted, {SortField::Name, SortOrder::Ascending}, 0);
    QCOMPARE(headers(sections), QStringList({"2022", "2024"}));
    QCOMPARE(names(sections[0].photos), QStringList({"a.jpg"}));
    QCOMPARE(names(sections[1].photos), QStringList({"b.jpg"}));

    const QVector<DateSection> descending =
        DateGrouper::buildSections(sorted, {SortField::DateModified, SortOrder::Descending}, 0);
    QCOMPARE(headers(descending), QStringList({"2024", "2022"}));
}

void TestGridLayout::emptyListMakesNoSections()
{
    QVERIFY(DateGrouper::buildSections({}, SortMode(), 2).isEmpty());
}

void TestGridLayout::labelsMatchFallbacksAndWeekdays()
{
    QCOMPARE(DateLabels::monthYearLabel(2024, 3), QStringLiteral("March 2024"));
    QCOMPARE(DateLabels::monthYearLabel(2024, 13), QStringLiteral("2024-13"));
    QCOMPARE(DateLabels::monthYearLabel(2024, 0), QStringLiteral("2024-0"));
    QCOMPARE(DateLabels::daySectionLabel(2024, 3, 4), QStringLiteral("Monday, March 4, 2024"));
    QCOMPARE(DateLabels::daySectionLabel(2024, 3, 3), QStringLiteral("Sunday, March 3, 2024"));
    QCOMPARE(DateLabels::daySectionLabel(2024, 2, 30), QStringLiteral("2024-02-30"));
    QCOMPARE(DateLabels::daySectionLabel(2024, 13, 1), QStringLiteral("2024-13-1"));

    QCOMPARE(DateLabels::sectionLabel(QStringLiteral("2024")), QStringLiteral("2024"));
    QCOMPARE(DateLabels::sectionLabel(QStringLiteral("2024-03")), QStringLiteral("March 2024"));
    QCOMPARE(DateLabels::sectionLabel(QStringLiteral("2024-03-04")),
             QStringLiteral("Monday, March 4, 2024"));
    QCOMPARE(DateLabels::sectionLabel(QStringLiteral("abc-def")), QStringLiteral("abc-def"));
    QCOMPARE(DateLabels::sectionLabel(QStringLiteral("2024-xx")), QStringLiteral("2024-xx"));
    QCOMPARE(DateLabels::sectionLabel(QStringLiteral("2024-03-xx")), QStringLiteral("2024-03-xx"));
}

void TestGridLayout::allZoomsKeepEqualRowHeightsAndNaturalTileRatios()
{
    QVector<PhotoItem> photos;
    for (int i = 0; i < 12; i++) {
        photos.push_back(photo(QStringLiteral("%1.mp4").arg(i), i % 2 == 0 ? 1.5 : 0.5, 1000,
                               std::nullopt, true));
    }
    for (double width : {400.0, 1000.0}) {
        double previousHeight = 0.0;
        for (int zoom = 0; zoom <= ZoomLevels::Max; zoom++) {
            const double height = ZoomLevels::rowHeight(zoom, width);
            QVERIFY(height > previousHeight);
            previousHeight = height;

            const QVector<GridRow> rows = JustifiedLayout::buildRows(
                photos, width, height, [](const PhotoItem &p) { return p.aspectRatio; });
            QVERIFY(!rows.isEmpty());
            const double available = width - JustifiedLayout::HPadding * 2.0;
            const double wide = std::min(1.5 * height, available);
            const double narrow = std::min(0.5 * height, available);
            for (const GridRow &row : rows) {
                QVERIFY(qAbs(row.height - height) < 0.001);
                QVERIFY(!row.items.isEmpty());
                for (const GridItem &item : row.items) {
                    QVERIFY(qAbs(item.width - wide) < 0.001 || qAbs(item.width - narrow) < 0.001);
                }
                double used = 0.0;
                for (const GridItem &item : row.items)
                    used += item.width;
                used += (row.items.size() - 1) * JustifiedLayout::Spacing;
                QVERIFY(used <= available + 0.01);
            }
            int placed = 0;
            for (const GridRow &row : rows)
                placed += row.items.size();
            QCOMPARE(placed, int(photos.size()));
        }
    }
}

void TestGridLayout::wrapsRowsWhenNextTileWouldOverflow()
{
    QVector<PhotoItem> photos;
    for (int i = 0; i < 7; i++)
        photos.push_back(photo(QStringLiteral("%1.jpg").arg(i)));
    const QVector<GridRow> rows =
        JustifiedLayout::buildRows(photos, 400.0, 100.0, [](const PhotoItem &p) { return p.aspectRatio; });
    QCOMPARE(rows.size(), 3);
    QCOMPARE(rows[0].items.size(), 3);
    QCOMPARE(rows[1].items.size(), 3);
    QCOMPARE(rows[2].items.size(), 1);
    for (const GridRow &row : rows)
        QVERIFY(qAbs(row.height - 100.0) < 0.001);
}

void TestGridLayout::lastRowIsNotStretched()
{
    const QVector<PhotoItem> photos = {photo(QStringLiteral("a.jpg")), photo(QStringLiteral("b.jpg"))};
    const QVector<GridRow> rows =
        JustifiedLayout::buildRows(photos, 400.0, 120.0, [](const PhotoItem &p) { return p.aspectRatio; });
    QCOMPARE(rows.size(), 1);
    QVERIFY(qAbs(rows[0].height - 120.0) < 0.001);
    QCOMPARE(rows[0].items.size(), 2);
    QVERIFY(qAbs(rows[0].items[0].width - 120.0) < 0.001);
    QVERIFY(qAbs(rows[0].items[1].width - 120.0) < 0.001);
}

void TestGridLayout::veryWideImageIsCappedAtAvailableWidth()
{
    const QVector<GridRow> rows = JustifiedLayout::buildRows(
        {photo(QStringLiteral("pano.jpg"), 10.0)}, 400.0, 100.0,
        [](const PhotoItem &p) { return p.aspectRatio; });
    QCOMPARE(rows.size(), 1);
    QCOMPARE(rows[0].items.size(), 1);
    QVERIFY(qAbs(rows[0].items[0].width - 396.0) < 0.001);
}

void TestGridLayout::invalidRatiosFallBackToSquare()
{
    const QVector<double> ratios = {0.0, -2.0, std::numeric_limits<double>::quiet_NaN(),
                                    std::numeric_limits<double>::infinity()};
    QVector<PhotoItem> photos;
    for (int i = 0; i < ratios.size(); i++)
        photos.push_back(photo(QStringLiteral("%1.jpg").arg(i), ratios[i]));
    const QVector<GridRow> rows =
        JustifiedLayout::buildRows(photos, 400.0, 100.0, [](const PhotoItem &p) { return p.aspectRatio; });
    int placed = 0;
    for (const GridRow &row : rows) {
        for (const GridItem &item : row.items) {
            placed++;
            QVERIFY(qAbs(item.width - 100.0) < 0.001);
        }
    }
    QCOMPARE(placed, int(photos.size()));
}

void TestGridLayout::emptyPhotosMakeNoRows()
{
    QVERIFY(JustifiedLayout::buildRows({}, 400.0, 100.0,
                                       [](const PhotoItem &p) { return p.aspectRatio; })
                .isEmpty());
}

void TestGridLayout::narrowWidthDoesNotCrash()
{
    const QVector<GridRow> rows = JustifiedLayout::buildRows(
        {photo(QStringLiteral("a.jpg"))}, 0.0, 100.0,
        [](const PhotoItem &p) { return p.aspectRatio; });
    QCOMPARE(rows.size(), 1);
    QCOMPARE(rows[0].items.size(), 1);
    QVERIFY(qAbs(rows[0].items[0].width - 1.0) < 0.001);
}

void TestGridLayout::buildPlacesHeadersAndRowsInTimelineOrder()
{
    const QVector<DateSection> sections = {
        {QStringLiteral("March 2024"),
         {photo(QStringLiteral("a.jpg")), photo(QStringLiteral("b.jpg")),
          photo(QStringLiteral("c.jpg"))}},
        {QStringLiteral("February 2024"), {photo(QStringLiteral("d.jpg"))}},
        {QStringLiteral("Empty"), {}},
    };
    const GridLayout layout = JustifiedLayout::build(
        sections, 400.0, 100.0, [](const PhotoItem &p) { return p.aspectRatio; });

    QCOMPARE(layout.entries.size(), 5);

    const TimelineEntry &first = layout.entries[0];
    QVERIFY(first.isHeader());
    QVERIFY(qAbs(first.start - 0.0) < 0.001);
    QVERIFY(qAbs(first.height - 46.0) < 0.001);

    const TimelineEntry &row = layout.entries[1];
    QVERIFY(!row.isHeader());
    QCOMPARE(row.rowIndex, 0);
    QVERIFY(qAbs(row.start - 46.0) < 0.001);
    QVERIFY(qAbs(row.height - 102.0) < 0.001);
    QCOMPARE(layout.rowsBySection[0][0].items.size(), 3);

    const TimelineEntry &secondHeader = layout.entries[2];
    QVERIFY(secondHeader.isHeader());
    QCOMPARE(secondHeader.sectionIndex, 1);
    QVERIFY(qAbs(secondHeader.start - 148.0) < 0.001);

    const TimelineEntry &secondRow = layout.entries[3];
    QVERIFY(!secondRow.isHeader());
    QVERIFY(qAbs(secondRow.start - 194.0) < 0.001);
    QVERIFY(qAbs(secondRow.height - 102.0) < 0.001);

    const TimelineEntry &lastHeader = layout.entries[4];
    QVERIFY(lastHeader.isHeader());
    QVERIFY(qAbs(lastHeader.start - 296.0) < 0.001);
    QVERIFY(qAbs(layout.totalHeight - 342.0) < 0.001);
}

void TestGridLayout::buildEmptySectionsHasNoEntries()
{
    const GridLayout layout = JustifiedLayout::build(
        {}, 400.0, 100.0, [](const PhotoItem &) { return 1.0; });
    QVERIFY(layout.entries.isEmpty());
    QVERIFY(qAbs(layout.totalHeight) < 0.001);
}

void TestGridLayout::displayRatioSwapsOnOddTurns()
{
    QVERIFY(qAbs(displayAspectRatio(1.5, 0) - 1.5) < 1e-9);
    QVERIFY(qAbs(displayAspectRatio(1.5, 1) - 1.0 / 1.5) < 1e-9);
    QVERIFY(qAbs(displayAspectRatio(1.5, 2) - 1.5) < 1e-9);
    QVERIFY(qAbs(displayAspectRatio(1.5, 3) - 1.0 / 1.5) < 1e-9);
    QVERIFY(qAbs(displayAspectRatio(1.5, -1) - 1.0 / 1.5) < 1e-9);
    QVERIFY(qAbs(displayAspectRatio(0.0, 0) - 1.0) < 1e-9);
    QVERIFY(qAbs(displayAspectRatio(std::numeric_limits<double>::quiet_NaN(), 1) - 1.0) < 1e-9);
}

void TestGridLayout::timelineBinarySearchFindsEntriesAndGaps()
{
    const QVector<DateSection> sections = {
        {QStringLiteral("A"),
         {photo(QStringLiteral("a.jpg")), photo(QStringLiteral("b.jpg")),
          photo(QStringLiteral("c.jpg"))}},
        {QStringLiteral("B"), {photo(QStringLiteral("d.jpg"))}},
    };
    const GridLayout layout = JustifiedLayout::build(
        sections, 400.0, 100.0, [](const PhotoItem &p) { return p.aspectRatio; });
    QCOMPARE(layout.entries.size(), 4);
    // header 0..46, row 46..148, header 148..194, row 194..296.
    QCOMPARE(Timeline::lastIndexAtOrBefore(layout, -5.0), 0);
    QCOMPARE(Timeline::lastIndexAtOrBefore(layout, 0.0), 0);
    QCOMPARE(Timeline::lastIndexAtOrBefore(layout, 45.9), 0);
    QCOMPARE(Timeline::lastIndexAtOrBefore(layout, 46.0), 1);
    QCOMPARE(Timeline::lastIndexAtOrBefore(layout, 147.9), 1);
    QCOMPARE(Timeline::lastIndexAtOrBefore(layout, 148.0), 2);
    QCOMPARE(Timeline::lastIndexAtOrBefore(layout, 193.9), 2);
    QCOMPARE(Timeline::lastIndexAtOrBefore(layout, 194.0), 3);
    QCOMPARE(Timeline::lastIndexAtOrBefore(layout, 99999.0), 3);

    const GridLayout empty = JustifiedLayout::build(
        {}, 400.0, 100.0, [](const PhotoItem &) { return 1.0; });
    QCOMPARE(Timeline::lastIndexAtOrBefore(empty, 10.0), -1);
}

static QVector<DateSection> manySections(int count, int photosPerSection = 1)
{
    QVector<DateSection> out;
    for (int s = 0; s < count; s++) {
        QVector<PhotoItem> items;
        for (int i = 0; i < photosPerSection; i++) {
            items.push_back(photo(QStringLiteral("%1-%2.jpg").arg(s).arg(i)));
        }
        out.push_back({QStringLiteral("Day %1").arg(s), items});
    }
    return out;
}

void TestGridLayout::dateIndicatorTracksViewportCenter()
{
    const QVector<DateSection> sections = manySections(100);
    const GridLayout layout = JustifiedLayout::build(
        sections, 400.0, 200.0, [](const PhotoItem &p) { return p.aspectRatio; });
    // Each section: header 46 + row 202 = 248.
    QVERIFY(qAbs(layout.entries[2].start - 248.0) < 0.001);
    QVERIFY(qAbs(layout.entries[3].start - 294.0) < 0.001);
    QCOMPARE(DateIndicator::activeSectionIndex(layout, 0.0, 100.0), 0);
    QCOMPARE(DateIndicator::activeSectionIndex(layout, 0.0, 500.0), 1);
    QCOMPARE(DateIndicator::activeLabel(layout, sections, 0.0, 500.0), QStringLiteral("Day 1"));
    QCOMPARE(DateIndicator::activeSectionIndex(layout, 2480.0 - 150.0, 300.0), 10);
    QCOMPARE(DateIndicator::activeSectionIndex(layout, 1000000.0, 300.0), 99);
    QCOMPARE(DateIndicator::activeLabel(layout, sections, 1000000.0, 300.0), QStringLiteral("Day 99"));
}

void TestGridLayout::dateIndicatorIsMissingForEmptyLayout()
{
    const GridLayout layout = JustifiedLayout::build(
        {}, 400.0, 100.0, [](const PhotoItem &) { return 1.0; });
    QCOMPARE(DateIndicator::activeSectionIndex(layout, 0.0, 800.0), -1);
    QVERIFY(DateIndicator::activeLabel(layout, {}, 0.0, 800.0).isEmpty());
}

void TestGridLayout::dateIndicatorHandlesRowAndHeaderEntries()
{
    const QVector<DateSection> sections = manySections(2);
    const GridLayout layout = JustifiedLayout::build(
        sections, 400.0, 100.0, [](const PhotoItem &p) { return p.aspectRatio; });
    QCOMPARE(DateIndicator::activeSectionIndex(layout, 0.0, 0.0), 0);
    QCOMPARE(DateIndicator::activeSectionIndex(layout, -100.0, 0.0), 0);
    QCOMPARE(DateIndicator::activeSectionIndex(layout, 100.0, 0.0), 0);
    QCOMPARE(DateIndicator::activeSectionIndex(layout, 150.0, 0.0), 1);
    QCOMPARE(DateIndicator::activeSectionIndex(layout, 200.0, 0.0), 1);
    QVERIFY(DateIndicator::activeLabel(layout, {}, 0.0, 0.0).isEmpty());
}

void TestGridLayout::gridAnchorKeepsTimelineRegionVisible()
{
    const QVector<DateSection> sections = manySections(100);
    const GridLayout zoomedIn = JustifiedLayout::build(
        sections, 400.0, 200.0, [](const PhotoItem &p) { return p.aspectRatio; });
    const double scroll = 50.0 * (46.0 + 200.0 + 2.0) + 150.0;
    const auto anchor = GridAnchor::capture(zoomedIn, sections, scroll);
    QVERIFY(anchor.has_value());
    QCOMPARE(anchor->path, QStringLiteral("/fixture/50-0.jpg"));
    QVERIFY(anchor->fraction > 0.0 && anchor->fraction < 1.0);

    const GridLayout zoomedOut = JustifiedLayout::build(
        sections, 400.0, 80.0, [](const PhotoItem &p) { return p.aspectRatio; });
    const auto restored = GridAnchor::restoreOffset(zoomedOut, sections, *anchor);
    QVERIFY(restored.has_value());
    const double section50Start = 50.0 * (46.0 + 80.0 + 2.0);
    QVERIFY(*restored > section50Start + 46.0);
    QVERIFY(*restored < section50Start + 46.0 + 80.0);
    const int active = DateIndicator::activeSectionIndex(zoomedOut, *restored, 800.0);
    QVERIFY(active >= 48 && active <= 58);
}

void TestGridLayout::gridAnchorOnHeaderUsesFirstPhotoOfSection()
{
    const QVector<DateSection> sections = manySections(5);
    const GridLayout layout = JustifiedLayout::build(
        sections, 400.0, 100.0, [](const PhotoItem &p) { return p.aspectRatio; });
    const auto anchor = GridAnchor::capture(layout, sections, 150.0);
    QVERIFY(anchor.has_value());
    QCOMPARE(anchor->path, QStringLiteral("/fixture/1-0.jpg"));
    QVERIFY(qAbs(anchor->fraction - 10.0 / 46.0) < 0.001);
}

void TestGridLayout::gridAnchorReturnsNullWhenNothingMatches()
{
    const QVector<DateSection> sections = manySections(2);
    const GridLayout layout = JustifiedLayout::build(
        sections, 400.0, 100.0, [](const PhotoItem &p) { return p.aspectRatio; });
    QVERIFY(!GridAnchor::capture(layout, {}, 0.0).has_value());
    QVERIFY(!GridAnchor::restoreOffset(layout, sections,
                                       ZoomAnchor{QStringLiteral("/missing.jpg"), 0.0})
                 .has_value());
    const GridLayout empty = JustifiedLayout::build(
        {}, 400.0, 100.0, [](const PhotoItem &) { return 1.0; });
    QVERIFY(!GridAnchor::capture(empty, sections, 0.0).has_value());
}

void TestGridLayout::gridAnchorWorksWithMultipleRowsPerSection()
{
    const QVector<DateSection> sections = {
        {QStringLiteral("Day 0"),
         {photo(QStringLiteral("a0.jpg")), photo(QStringLiteral("a1.jpg")),
          photo(QStringLiteral("a2.jpg")), photo(QStringLiteral("a3.jpg")),
          photo(QStringLiteral("a4.jpg")), photo(QStringLiteral("a5.jpg")),
          photo(QStringLiteral("a6.jpg"))}},
    };
    const GridLayout layout = JustifiedLayout::build(
        sections, 400.0, 100.0, [](const PhotoItem &p) { return p.aspectRatio; });
    QCOMPARE(layout.rowsBySection[0].size(), 3);
    // Header 46 + row 102 + row 102 = 250: row 2 holds the last photo.
    const auto anchor = GridAnchor::capture(layout, sections, 250.0 + 30.0);
    QVERIFY(anchor.has_value());
    QCOMPARE(anchor->path, QStringLiteral("/fixture/a6.jpg"));

    const GridLayout wider = JustifiedLayout::build(
        sections, 800.0, 100.0, [](const PhotoItem &p) { return p.aspectRatio; });
    QCOMPARE(wider.rowsBySection[0].size(), 1);
    const auto restored = GridAnchor::restoreOffset(wider, sections, *anchor);
    QVERIFY(restored.has_value());
    QVERIFY(qAbs(*restored - (46.0 + anchor->fraction * 100.0 - 8.0)) < 0.01);
    const TimelineEntry &rowEntry = wider.entries[1];
    QCOMPARE(rowEntry.rowIndex, 0);
    QVERIFY(qAbs((*restored - rowEntry.start) - (anchor->fraction * 100.0 - 8.0)) < 0.01);
}

void TestGridLayout::gridAnchorFallsBackToNextPhotoWhenAnchorIsGone()
{
    const QVector<DateSection> sections = {
        {QStringLiteral("Day 0"),
         {photo(QStringLiteral("a.jpg")), photo(QStringLiteral("b.jpg")),
          photo(QStringLiteral("c.jpg"))}},
        {QStringLiteral("Day 1"), {photo(QStringLiteral("d.jpg")), photo(QStringLiteral("e.jpg"))}},
    };
    const GridLayout layout = JustifiedLayout::build(
        sections, 400.0, 100.0, [](const PhotoItem &p) { return p.aspectRatio; });
    // Row 0 holds a, b, c and starts after the 46 px header.
    const auto anchor = GridAnchor::capture(layout, sections, 46.0 + 20.0);
    QVERIFY(anchor.has_value());
    QCOMPARE(anchor->path, QStringLiteral("/fixture/a.jpg"));
    QCOMPARE(anchor->fallbackPaths.value(0), QStringLiteral("/fixture/b.jpg"));
    QCOMPARE(anchor->fallbackPaths.value(1), QStringLiteral("/fixture/c.jpg"));

    // Delete a and b. The restore must use c, not jump to the top.
    QVector<DateSection> updated = sections;
    updated[0].photos.erase(
        std::remove_if(updated[0].photos.begin(), updated[0].photos.end(),
                       [](const PhotoItem &p) {
                           return p.name == QStringLiteral("a.jpg") ||
                                  p.name == QStringLiteral("b.jpg");
                       }),
        updated[0].photos.end());
    const GridLayout rebuilt = JustifiedLayout::build(
        updated, 400.0, 100.0, [](const PhotoItem &p) { return p.aspectRatio; });
    const auto restored = GridAnchor::restoreOffset(rebuilt, updated, *anchor);
    QVERIFY(restored.has_value());
    QVERIFY2(qAbs(*restored - (46.0 - 8.0)) < 0.01, qPrintable(QString::number(*restored)));
}

void TestGridLayout::gridAnchorRoundTripsAtTopAndHeader()
{
    const QVector<DateSection> sections = manySections(5);
    const GridLayout layout = JustifiedLayout::build(
        sections, 400.0, 100.0, [](const PhotoItem &p) { return p.aspectRatio; });
    const auto top = GridAnchor::capture(layout, sections, 0.0);
    QVERIFY(top.has_value());
    QVERIFY(top->inHeader);
    QCOMPARE(top->path, QStringLiteral("/fixture/0-0.jpg"));
    const auto topRestored = GridAnchor::restoreOffset(layout, sections, *top);
    QVERIFY(topRestored.has_value());
    QVERIFY2(qAbs(*topRestored) < 0.01, qPrintable(QString::number(*topRestored)));

    const auto header = GridAnchor::capture(layout, sections, 20.0);
    QVERIFY(header.has_value());
    QVERIFY(header->inHeader);
    const auto headerRestored = GridAnchor::restoreOffset(layout, sections, *header);
    QVERIFY(headerRestored.has_value());
    QVERIFY2(qAbs(*headerRestored - 20.0) < 0.01, qPrintable(QString::number(*headerRestored)));

    const GridLayout zoomed = JustifiedLayout::build(
        sections, 400.0, 200.0, [](const PhotoItem &p) { return p.aspectRatio; });
    const auto headerZoomed = GridAnchor::restoreOffset(zoomed, sections, *header);
    QVERIFY(headerZoomed.has_value());
    QVERIFY2(qAbs(*headerZoomed - 20.0) < 0.01, qPrintable(QString::number(*headerZoomed)));

    const auto row = GridAnchor::capture(layout, sections, 60.0);
    QVERIFY(row.has_value());
    QVERIFY(!row->inHeader);
    const auto rowRestored = GridAnchor::restoreOffset(layout, sections, *row);
    QVERIFY(rowRestored.has_value());
    QVERIFY2(qAbs(*rowRestored - 60.0) < 0.01, qPrintable(QString::number(*rowRestored)));
    const auto rowZoomed = GridAnchor::restoreOffset(zoomed, sections, *row);
    QVERIFY(rowZoomed.has_value());
    // Row 0 starts at 46 and is 100 high; 8 below scroll 60 is 22 px into it.
    const double expectedZoom = 46.0 + 0.22 * 200.0 - 8.0;
    QVERIFY2(qAbs(*rowZoomed - expectedZoom) < 0.01, qPrintable(QString::number(*rowZoomed)));
}

void TestGridLayout::gridAnchorLargeDeleteUsesSectionFallback()
{
    QVector<PhotoItem> items;
    for (int i = 0; i < 100; i++)
        items.push_back(photo(QStringLiteral("p%1.jpg").arg(i)));
    const QVector<DateSection> sections = {{QStringLiteral("Day 0"), items}};
    const GridLayout layout = JustifiedLayout::build(
        sections, 800.0, 100.0, [](const PhotoItem &p) { return p.aspectRatio; });
    // 7 square tiles per row. Row 2 starts at 46 + 2 * 102 = 250.
    const auto anchor = GridAnchor::capture(layout, sections, 250.0 + 30.0);
    QVERIFY(anchor.has_value());
    QCOMPARE(anchor->path, QStringLiteral("/fixture/p14.jpg"));
    QCOMPARE(anchor->fallbackPhotoIndex, 14);
    QCOMPARE(anchor->fallbackPaths.size(), 32);

    QVector<DateSection> removed = sections;
    removed[0].photos.clear();
    for (int i = 0; i < 100; i++) {
        if (i < 14 || i > 46)
            removed[0].photos.push_back(items[i]);
    }
    const GridLayout rebuilt = JustifiedLayout::build(
        removed, 800.0, 100.0, [](const PhotoItem &p) { return p.aspectRatio; });
    const auto restored = GridAnchor::restoreOffset(rebuilt, removed, *anchor);
    QVERIFY(restored.has_value());
    QVERIFY2(qAbs(*restored - (46.0 + 2.0 * 102.0 - 8.0)) < 0.01,
             qPrintable(QString::number(*restored)));
}

void TestGridLayout::largeTimelineOnlyRequestsNearbyThumbnails()
{
    const QVector<DateSection> sections = manySections(2000, 9);
    const GridLayout layout = JustifiedLayout::build(
        sections, 800.0, 120.0, [](const PhotoItem &p) { return p.aspectRatio; });
    // Width 800 leaves 796; 6 square tiles per row; 9 photos make 2 rows.
    QCOMPARE(layout.rowsBySection[0].size(), 2);
    QVERIFY(qAbs(layout.entries[3].start - 290.0) < 0.001);

    const QVector<PhotoItem> initial =
        VisibleItemsPlanner::visiblePhotos(layout, 0.0, 600.0);
    QVERIFY(!initial.isEmpty());
    QVERIFY2(initial.size() < 100, qPrintable(QString::number(initial.size())));
    for (const PhotoItem &p : initial)
        QVERIFY(!p.path.startsWith(QStringLiteral("/fixture/1999/")));

    const QVector<PhotoItem> afterScroll =
        VisibleItemsPlanner::visiblePhotos(layout, 1200.0, 600.0);
    QVERIFY(!afterScroll.isEmpty());
    QVERIFY2(afterScroll.size() < 150, qPrintable(QString::number(afterScroll.size())));
    for (const PhotoItem &p : afterScroll) {
        QVERIFY(!p.path.startsWith(QStringLiteral("/fixture/0/")));
        QVERIFY(!p.path.startsWith(QStringLiteral("/fixture/1999/")));
    }
    QSet<QString> allRequested;
    for (const PhotoItem &p : initial)
        allRequested.insert(p.path);
    for (const PhotoItem &p : afterScroll)
        allRequested.insert(p.path);
    QVERIFY(allRequested.size() < 200);

    const VisibleItemsPlanner::EntryRange range =
        VisibleItemsPlanner::visibleEntryRange(layout, 290.0 * 1000.0, 600.0, 0.0);
    QVERIFY(range.isValid());
    const QVector<PhotoItem> middle =
        VisibleItemsPlanner::photosForEntries(layout, range.first, range.last);
    QVERIFY(!middle.isEmpty());
    QVERIFY(middle.size() < 100);
    for (const PhotoItem &p : middle)
        QVERIFY(!p.path.startsWith(QStringLiteral("/fixture/0/")));
}

void TestGridLayout::visibleEntryRangeIsEmptyForEmptyLayout()
{
    const GridLayout layout = JustifiedLayout::build(
        {}, 400.0, 100.0, [](const PhotoItem &) { return 1.0; });
    QVERIFY(!VisibleItemsPlanner::visibleEntryRange(layout, 0.0, 800.0).isValid());
    QVERIFY(VisibleItemsPlanner::visiblePhotos(layout, 0.0, 800.0).isEmpty());
    const QVector<DateSection> sections = manySections(1);
    const GridLayout one = JustifiedLayout::build(
        sections, 400.0, 100.0, [](const PhotoItem &p) { return p.aspectRatio; });
    QVERIFY(!VisibleItemsPlanner::visibleEntryRange(one, 100000.0, 100.0).isValid());
}

void TestGridLayout::photosForEntriesSkipsHeadersAndClampsRange()
{
    const QVector<DateSection> sections = {
        {QStringLiteral("Day 0"), {photo(QStringLiteral("a.jpg")), photo(QStringLiteral("b.jpg"))}},
        {QStringLiteral("Empty"), {}},
    };
    const GridLayout layout = JustifiedLayout::build(
        sections, 400.0, 100.0, [](const PhotoItem &p) { return p.aspectRatio; });
    QCOMPARE(layout.entries.size(), 3);
    QVERIFY(VisibleItemsPlanner::photosForEntries(layout, 0, 0).isEmpty());
    QCOMPARE(names(VisibleItemsPlanner::photosForEntries(layout, 1, 2)),
             QStringList({"a.jpg", "b.jpg"}));
    QCOMPARE(names(VisibleItemsPlanner::photosForEntries(layout, -10, 1000)),
             QStringList({"a.jpg", "b.jpg"}));
    QVERIFY(VisibleItemsPlanner::photosForEntries(layout, 2, 1).isEmpty());
}

void TestGridLayout::visibleEntryRangeUsesInclusiveEdgesAndMargin()
{
    const QVector<DateSection> sections = manySections(2);
    const GridLayout layout = JustifiedLayout::build(
        sections, 400.0, 100.0, [](const PhotoItem &p) { return p.aspectRatio; });
    VisibleItemsPlanner::EntryRange range =
        VisibleItemsPlanner::visibleEntryRange(layout, 0.0, 100.0, 0.0);
    QVERIFY(range.isValid());
    QCOMPARE(range.first, 0);
    QCOMPARE(range.last, 1);
    range = VisibleItemsPlanner::visibleEntryRange(layout, 0.0, 46.0, 0.0);
    QCOMPARE(range.first, 0);
    QCOMPARE(range.last, 1);
    QVERIFY(!VisibleItemsPlanner::visibleEntryRange(layout, -100.0, 0.0, 0.0).isValid());
    range = VisibleItemsPlanner::visibleEntryRange(layout, 100.0, 100.0, 100.0);
    QCOMPARE(range.first, 0);
    QCOMPARE(range.last, 3);
}

QTEST_MAIN(TestGridLayout)
#include "tst_gridlayout.moc"
