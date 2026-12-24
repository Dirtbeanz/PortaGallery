#include "gridlayout.h"
#include "photogridview.h"

#include <QApplication>
#include <QColor>
#include <QLabel>
#include <QScrollBar>
#include <QtTest>
#include <algorithm>
#include <cmath>

class TestPhotoGrid : public QObject {
    Q_OBJECT

private slots:
    void indicatorShowsDuringScrollAndHidesAfterDelay();
    void visiblePhotosStayBoundedAndChangeOnScroll();
    void zoomChangeKeepsAnchorPhoto();
    void widestZoomKeepsAllVisibleThumbnails();
    void selectionApiReportsCountAndClears();
    void videoBadgeStaysVisibleOverThumbnail();
    void rebuildAfterDeleteKeepsScrollAndUsesFallback();
    void zoomNearTimelineEndKeepsAnchorVisible();
};

static QVector<DateSection> makeSections(int count)
{
    QVector<DateSection> sections;
    sections.reserve(count);
    const double ratios[] = {1.5, 0.75, 1.0};
    for (int s = 0; s < count; s++) {
        DateSection section;
        section.header = QStringLiteral("Section %1").arg(s);
        for (int p = 0; p < 3; p++) {
            PhotoItem item;
            item.path = QStringLiteral("/lib/s%1p%2.jpg").arg(s).arg(p);
            item.name = QStringLiteral("s%1p%2.jpg").arg(s).arg(p);
            item.sizeBytes = 100;
            item.modifiedAtMs = 1000 + s * 10 + p;
            item.aspectRatio = ratios[p];
            item.aspectRatioKnown = true;
            item.dateTakenMs = 1700000000000LL + (s * 3 + p) * 60000LL;
            section.photos.push_back(item);
        }
        sections.push_back(section);
    }
    return sections;
}

static QVector<DateSection> makeDenseSections(int sectionCount, int perSection)
{
    QVector<DateSection> sections;
    const double ratios[] = {1.5, 0.75, 1.0};
    for (int s = 0; s < sectionCount; s++) {
        DateSection section;
        section.header = QStringLiteral("Section %1").arg(s);
        for (int p = 0; p < perSection; p++) {
            PhotoItem item;
            item.path = QStringLiteral("/lib/dense/s%1p%2.jpg").arg(s).arg(p);
            item.name = QStringLiteral("s%1p%2.jpg").arg(s).arg(p);
            item.sizeBytes = 100;
            item.modifiedAtMs = 1000 + s * 1000 + p;
            item.aspectRatio = ratios[p % 3];
            item.aspectRatioKnown = true;
            item.dateTakenMs = 1700000000000LL + (s * 1000 + p) * 60000LL;
            section.photos.push_back(item);
        }
        sections.push_back(section);
    }
    return sections;
}

static int totalPhotos(const QVector<DateSection> &sections)
{
    int total = 0;
    for (const DateSection &s : sections)
        total += int(s.photos.size());
    return total;
}

void TestPhotoGrid::indicatorShowsDuringScrollAndHidesAfterDelay()
{
    PhotoGridWidget grid;
    grid.resize(900, 600);
    grid.show();
    QTest::qWait(30);
    grid.setContent(makeSections(20), {}, std::nullopt, ZoomLevels::Default);
    QTest::qWait(50);

    QLabel *indicator = grid.findChild<QLabel *>(QStringLiteral("dateIndicator"));
    QVERIFY(indicator);
    QVERIFY(!indicator->isVisible());
    QScrollBar *bar = grid.verticalScrollBar();
    QVERIFY(bar->maximum() > 0);

    const auto sectionIndex = [](const QString &text) {
        return text.startsWith(QStringLiteral("Section "))
                   ? text.mid(QStringLiteral("Section ").size()).toInt()
                   : -1;
    };
    bar->setValue(bar->maximum() / 2);
    QTRY_VERIFY_WITH_TIMEOUT(indicator->isVisible(), 300);
    const QString midText = indicator->text();
    const int midIndex = sectionIndex(midText);
    QVERIFY2(midIndex >= 0, qPrintable(midText));

    bar->setValue(bar->maximum());
    QTRY_VERIFY_WITH_TIMEOUT(indicator->isVisible() && indicator->text() != midText, 300);
    QVERIFY2(sectionIndex(indicator->text()) > midIndex, qPrintable(indicator->text()));

    // No scroll for 900 ms hides the indicator again.
    QTRY_VERIFY_WITH_TIMEOUT(!indicator->isVisible(), 1500);
}

void TestPhotoGrid::visiblePhotosStayBoundedAndChangeOnScroll()
{
    PhotoGridWidget grid;
    grid.resize(900, 600);
    grid.show();
    QTest::qWait(30);

    QVector<PhotoItem> lastVisible;
    int emissions = 0;
    QObject::connect(&grid, &PhotoGridWidget::visiblePhotosChanged,
                     [&](const QVector<PhotoItem> &photos) {
                         lastVisible = photos;
                         ++emissions;
                     });
    const QVector<DateSection> sections = makeSections(20);
    const int total = totalPhotos(sections);
    grid.setContent(sections, {}, std::nullopt, ZoomLevels::Default);
    QTest::qWait(50);

    QVERIFY(emissions >= 1);
    QVERIFY(!lastVisible.isEmpty());
    QVERIFY2(lastVisible.size() < total / 2,
             qPrintable(QStringLiteral("%1 of %2").arg(lastVisible.size()).arg(total)));
    const QString firstVisible = lastVisible.first().path;

    QScrollBar *bar = grid.verticalScrollBar();
    QVERIFY(bar->maximum() > 0);
    bar->setValue(bar->maximum());
    QTRY_VERIFY_WITH_TIMEOUT(lastVisible.first().path != firstVisible, 500);
    QVERIFY(!lastVisible.isEmpty());
    QVERIFY2(lastVisible.size() < total / 2,
             qPrintable(QStringLiteral("%1 of %2").arg(lastVisible.size()).arg(total)));
    QCOMPARE(lastVisible.last().path, QStringLiteral("/lib/s19p2.jpg"));
}

void TestPhotoGrid::zoomChangeKeepsAnchorPhoto()
{
    PhotoGridWidget grid;
    grid.resize(900, 600);
    grid.show();
    QTest::qWait(30);
    grid.setContent(makeSections(20), {}, std::nullopt, ZoomLevels::Default);
    QTest::qWait(50);

    QScrollBar *bar = grid.verticalScrollBar();
    QVERIFY(bar->maximum() > 0);
    int value = bar->maximum() / 2;
    bar->setValue(value);
    QTest::qWait(20);

    // Move the viewport top into the middle of a row so the anchor is stable.
    std::optional<ZoomAnchor> anchor = grid.captureAnchor();
    QVERIFY(anchor.has_value());
    for (int i = 0; i < 80 && (anchor->fraction < 0.3 || anchor->fraction > 0.7); i++) {
        const int delta = qRound((0.5 - anchor->fraction) * 120.0);
        value = std::clamp(value + (delta == 0 ? 5 : delta), 0, bar->maximum());
        bar->setValue(value);
        QTest::qWait(5);
        anchor = grid.captureAnchor();
        QVERIFY(anchor.has_value());
    }
    QVERIFY(anchor->fraction >= 0.3 && anchor->fraction <= 0.7);

    grid.setZoomLevel(ZoomLevels::Min);
    QTest::qWait(50);
    const std::optional<ZoomAnchor> after = grid.captureAnchor();
    QVERIFY(after.has_value());
    QCOMPARE(after->path, anchor->path);
    QVERIFY(std::abs(after->fraction - anchor->fraction) < 0.25);
}

void TestPhotoGrid::widestZoomKeepsAllVisibleThumbnails()
{
    PhotoGridWidget grid;
    grid.resize(1200, 600);
    grid.show();
    QTest::qWait(30);
    QVector<PhotoItem> lastVisible;
    QObject::connect(&grid, &PhotoGridWidget::visiblePhotosChanged,
                     [&](const QVector<PhotoItem> &photos) { lastVisible = photos; });
    grid.setContent(makeDenseSections(4, 300), {}, std::nullopt, ZoomLevels::Min);
    QTest::qWait(80);
    QVERIFY2(lastVisible.size() > 450,
             qPrintable(QStringLiteral("visible=%1").arg(lastVisible.size())));

    QPixmap pixmap(320, 240);
    pixmap.fill(Qt::darkGray);
    for (const PhotoItem &photo : lastVisible)
        grid.setThumbnail(photo, pixmap);
    for (const PhotoItem &photo : lastVisible) {
        QVERIFY2(!grid.needsThumbnail(photo),
                 qPrintable(QStringLiteral("evicted %1").arg(photo.path)));
    }
    // A repaint must not drop tiles from the memory cache.
    grid.grab();
    for (const PhotoItem &photo : lastVisible)
        QVERIFY(!grid.needsThumbnail(photo));
}

void TestPhotoGrid::selectionApiReportsCountAndClears()
{
    PhotoGridWidget grid;
    grid.resize(900, 600);
    grid.show();
    QTest::qWait(30);
    grid.setContent(makeSections(4), {}, std::nullopt, ZoomLevels::Default);
    QTest::qWait(30);
    QCOMPARE(grid.selectedCount(), 0);
    int changes = 0;
    QObject::connect(&grid, &PhotoGridWidget::selectionChanged, [&] { ++changes; });
    grid.selectAll();
    QCOMPARE(grid.selectedCount(), 12);
    QCOMPARE(grid.selectedPaths().size(), 12);
    QVERIFY(changes >= 1);
    grid.clearSelection();
    QCOMPARE(grid.selectedCount(), 0);
    QVERIFY(grid.selectedPaths().isEmpty());
}

void TestPhotoGrid::videoBadgeStaysVisibleOverThumbnail()
{
    PhotoItem clip;
    clip.path = QStringLiteral("/lib/clip.mp4");
    clip.name = QStringLiteral("clip.mp4");
    clip.sizeBytes = 100;
    clip.modifiedAtMs = 1000;
    clip.aspectRatio = 1.0;
    clip.aspectRatioKnown = true;
    clip.isVideo = true;
    clip.dateTakenMs = 1700000000000LL;
    DateSection section;
    section.header = QStringLiteral("March 2024");
    section.photos.push_back(clip);
    const QVector<DateSection> sections = {section};

    PhotoGridWidget grid;
    grid.resize(600, 400);
    grid.show();
    QTest::qWait(30);
    const double zoom = ZoomLevels::Default;
    const double rowHeight = ZoomLevels::rowHeight(zoom, grid.width());
    const GridLayout layout = JustifiedLayout::build(
        sections, grid.width(), rowHeight, [](const PhotoItem &p) { return p.aspectRatio; });
    QVERIFY(layout.entries.size() >= 2);
    const TimelineEntry &rowEntry = layout.entries[1];
    const GridItem &item = layout.rowsBySection[0][0].items.first();
    const QRectF tile(JustifiedLayout::HPadding, rowEntry.start, item.width, rowEntry.height);

    QPixmap blue(300, 200);
    blue.fill(QColor(40, 90, 220));

    PhotoItem still = clip;
    still.isVideo = false;
    DateSection stillSection = section;
    stillSection.photos = {still};
    grid.setContent({stillSection}, {}, std::nullopt, zoom);
    grid.setThumbnail(still, blue);
    QTest::qWait(50);
    const QImage stillShot = grid.grab().toImage();

    grid.setContent(sections, {}, std::nullopt, zoom);
    grid.setThumbnail(clip, blue);
    QTest::qWait(50);
    const QImage videoShot = grid.grab().toImage();

    // The badge sits in the lower-left corner of the tile, over the image.
    const QRect badge(int(tile.left()) + 6, int(tile.bottom()) - 26, 32, 22);
    int changed = 0;
    for (int y = badge.top(); y <= badge.bottom(); ++y) {
        for (int x = badge.left(); x <= badge.right(); ++x) {
            if (!videoShot.rect().contains(x, y) || !stillShot.rect().contains(x, y))
                continue;
            const QColor a = stillShot.pixelColor(x, y);
            const QColor b = videoShot.pixelColor(x, y);
            if (qAbs(a.red() - b.red()) + qAbs(a.green() - b.green()) +
                    qAbs(a.blue() - b.blue()) > 30) {
                ++changed;
            }
        }
    }
    QVERIFY2(changed >= 40, qPrintable(QStringLiteral("changed=%1").arg(changed)));
}

void TestPhotoGrid::rebuildAfterDeleteKeepsScrollAndUsesFallback()
{
    PhotoGridWidget grid;
    grid.resize(900, 600);
    grid.show();
    QTest::qWait(30);
    QVector<PhotoItem> visible;
    QObject::connect(&grid, &PhotoGridWidget::visiblePhotosChanged,
                     [&](const QVector<PhotoItem> &photos) { visible = photos; });
    const QVector<DateSection> sections = makeSections(20);
    grid.setContent(sections, {}, std::nullopt, ZoomLevels::Default);
    QTest::qWait(50);

    QScrollBar *bar = grid.verticalScrollBar();
    QVERIFY(bar->maximum() > 0);
    bar->setValue(bar->maximum() / 2);
    QTest::qWait(20);
    const auto anchor = grid.captureAnchor();
    QVERIFY(anchor.has_value());
    QVERIFY(!anchor->fallbackPaths.isEmpty());
    const int oldScroll = bar->value();
    QVERIFY(oldScroll > 0);

    // A rescan clears the grid first; MainWindow passes the saved anchor back.
    grid.clear();
    grid.setContent(sections, {}, anchor, ZoomLevels::Default);
    QTest::qWait(50);
    QVERIFY(grid.verticalScrollBar()->value() > 0);
    const auto normal = grid.captureAnchor();
    QVERIFY(normal.has_value());
    QCOMPARE(normal->path, anchor->path);

    // Delete the anchor photo and the first fallback, then rebuild as after a trash.
    QVector<DateSection> updated = sections;
    const QString firstFallback = anchor->fallbackPaths.first();
    const QString secondFallback = anchor->fallbackPaths.size() > 1
                                        ? anchor->fallbackPaths.at(1)
                                        : QString();
    for (DateSection &sec : updated) {
        sec.photos.erase(
            std::remove_if(sec.photos.begin(), sec.photos.end(), [&](const PhotoItem &p) {
                return p.path == anchor->path || p.path == firstFallback ||
                       (!secondFallback.isEmpty() && p.path == secondFallback);
            }),
            sec.photos.end());
    }
    grid.clear();
    grid.setContent(updated, {}, anchor, ZoomLevels::Default);
    QTest::qWait(50);
    const QScrollBar *afterBar = grid.verticalScrollBar();
    QVERIFY(afterBar->value() > 0);
    const auto after = grid.captureAnchor();
    QVERIFY(after.has_value());
    QVERIFY(after->path != anchor->path);
    QVERIFY(visible.size() > 0);
    const QString expected = anchor->fallbackPaths.size() > 2 ? anchor->fallbackPaths.at(2)
                                                              : anchor->fallbackPaths.last();
    QVERIFY2(std::any_of(visible.begin(), visible.end(),
                         [&](const PhotoItem &p) { return p.path == expected; }),
             qPrintable(QStringLiteral("expected %1 near restored view").arg(expected)));
}

void TestPhotoGrid::zoomNearTimelineEndKeepsAnchorVisible()
{
    PhotoGridWidget grid;
    grid.resize(900, 600);
    grid.show();
    QTest::qWait(30);
    QVector<PhotoItem> visible;
    QObject::connect(&grid, &PhotoGridWidget::visiblePhotosChanged,
                     [&](const QVector<PhotoItem> &photos) { visible = photos; });
    const QVector<DateSection> sections = makeSections(20);
    grid.setContent(sections, {}, std::nullopt, ZoomLevels::Default);
    QTest::qWait(50);
    QScrollBar *bar = grid.verticalScrollBar();
    QVERIFY(bar->maximum() > 0);
    bar->setValue(bar->maximum());
    QTest::qWait(20);

    for (int zoom : {ZoomLevels::Min, ZoomLevels::Max, ZoomLevels::Default, ZoomLevels::Min}) {
        const auto before = grid.captureAnchor();
        QVERIFY(before.has_value());
        grid.setZoomLevel(zoom);
        QTest::qWait(50);
        const auto after = grid.captureAnchor();
        QVERIFY(after.has_value());
        QVERIFY2(std::any_of(visible.begin(), visible.end(),
                             [&](const PhotoItem &p) { return p.path == before->path; }),
                 qPrintable(QStringLiteral("zoom %1 lost %2").arg(zoom).arg(before->path)));
    }
}

QTEST_MAIN(TestPhotoGrid)
#include "tst_photogrid.moc"
