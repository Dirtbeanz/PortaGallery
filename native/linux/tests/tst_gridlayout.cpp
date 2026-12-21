#include "gridlayout.h"

#include <QDate>
#include <QDateTime>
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
    QCOMPARE(ZoomLevels::clamp(99), 3);
    QCOMPARE(ZoomLevels::Default, 1);

    const double phone[4] = {39.2, 50.4, 78.4, 119.0};
    const double tablet[4] = {47.6, 61.2, 95.2, 144.5};
    const double desktop[4] = {56.0, 72.0, 112.0, 170.0};
    for (int zoom = 0; zoom <= 3; zoom++) {
        QVERIFY(qAbs(ZoomLevels::rowHeight(zoom, 400.0) - phone[zoom]) < 0.001);
        QVERIFY(qAbs(ZoomLevels::rowHeight(zoom, 700.0) - tablet[zoom]) < 0.001);
        QVERIFY(qAbs(ZoomLevels::rowHeight(zoom, 1000.0) - desktop[zoom]) < 0.001);
    }
    QVERIFY(qAbs(ZoomLevels::rowHeight(0, 599.9) - 39.2) < 0.01);
    QVERIFY(qAbs(ZoomLevels::rowHeight(0, 600.0) - 47.6) < 0.01);
    QVERIFY(qAbs(ZoomLevels::rowHeight(0, 900.0) - 56.0) < 0.01);
}

void TestGridLayout::zoomLevelsGrowWithEachLevel()
{
    for (double width : {400.0, 1000.0}) {
        double previous = 0.0;
        for (int zoom = 0; zoom <= 3; zoom++) {
            const double height = ZoomLevels::rowHeight(zoom, width);
            QVERIFY(height > previous);
            previous = height;
        }
    }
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
    QCOMPARE(DateGrouper::dateKey(ms, 0), QStringLiteral("2024"));
    QCOMPARE(DateGrouper::dateKey(ms, -1), QStringLiteral("2024"));
    QCOMPARE(DateGrouper::dateKey(ms, 1), QStringLiteral("2024-03"));
    QCOMPARE(DateGrouper::dateKey(ms, 2), QStringLiteral("2024-03-04"));
    QCOMPARE(DateGrouper::dateKey(ms, 3), QStringLiteral("2024-03-04"));
}

void TestGridLayout::groupsByYearMonthAndDayWithMatchingLabels()
{
    const QVector<PhotoItem> photos = {
        photo(QStringLiteral("a.jpg"), 1.0, 10, millis(2024, 3, 4)),
        photo(QStringLiteral("b.jpg"), 1.0, 10, millis(2024, 3, 5)),
        photo(QStringLiteral("c.jpg"), 1.0, 10, millis(2023, 12, 31)),
    };
    const SortMode mode{SortField::DateTaken, SortOrder::Descending};

    const QVector<DateSection> byYear = DateGrouper::buildSections(photos, mode, 0);
    QCOMPARE(headers(byYear), QStringList({"2024", "2023"}));
    QCOMPARE(names(byYear[0].photos), QStringList({"a.jpg", "b.jpg"}));
    QCOMPARE(names(byYear[1].photos), QStringList({"c.jpg"}));

    const QVector<DateSection> byMonth = DateGrouper::buildSections(photos, mode, 1);
    QCOMPARE(headers(byMonth), QStringList({"March 2024", "December 2023"}));
    QCOMPARE(names(byMonth[0].photos), QStringList({"a.jpg", "b.jpg"}));

    const QVector<DateSection> byDay = DateGrouper::buildSections(photos, mode, 2);
    QCOMPARE(headers(byDay), QStringList({"Tuesday, March 5, 2024", "Monday, March 4, 2024",
                                          "Sunday, December 31, 2023"}));
    QCOMPARE(names(byDay[1].photos), QStringList({"a.jpg"}));
    const QVector<DateSection> byDay3 = DateGrouper::buildSections(photos, mode, 3);
    QCOMPARE(headers(byDay3), headers(byDay));
    QCOMPARE(names(byDay3[0].photos), names(byDay[0].photos));
    QCOMPARE(names(byDay3[1].photos), names(byDay[1].photos));
    QCOMPARE(names(byDay3[2].photos), names(byDay[2].photos));
}

void TestGridLayout::dateTakenGroupingFallsBackToModifiedTime()
{
    const QVector<PhotoItem> photos = {
        photo(QStringLiteral("taken.jpg"), 1.0, 1, millis(2024, 3, 4)),
        photo(QStringLiteral("undated.jpg"), 1.0, millis(2022, 1, 15)),
    };
    const QStringList descendingHeaders[4] = {
        {"2024", "2022"},
        {"March 2024", "January 2022"},
        {"Monday, March 4, 2024", "Saturday, January 15, 2022"},
        {"Monday, March 4, 2024", "Saturday, January 15, 2022"},
    };
    for (int zoom = 0; zoom <= 3; zoom++) {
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
        DateGrouper::buildSections(photos, {SortField::DateTaken, SortOrder::Descending}, 2);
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
    QVERIFY(DateGrouper::buildSections({}, SortMode(), 1).isEmpty());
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
        for (int zoom = 0; zoom <= 3; zoom++) {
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

QTEST_MAIN(TestGridLayout)
#include "tst_gridlayout.moc"
