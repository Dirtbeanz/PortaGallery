#include "gridlayout.h"
#include "photogridview.h"

#include <QApplication>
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

QTEST_MAIN(TestPhotoGrid)
#include "tst_photogrid.moc"
