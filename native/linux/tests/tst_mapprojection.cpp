#include "mapprojection.h"

#include <QtTest>
#include <algorithm>
#include <cmath>

class TestMapProjection : public QObject {
    Q_OBJECT

private slots:
    void projectAndUnprojectRoundTrip();
    void worldIsSquareAndZoomDoublesSize();
    void centerPointAppearsAtViewCenter();
    void panMovesCenterOppositeToDrag();
    void zoomAroundKeepsAnchorGeoPointUnderAnchor();
    void visibleTilesCoverTheViewport();
    void zoomIsClamped();
};

void TestMapProjection::projectAndUnprojectRoundTrip()
{
    const QVector<GeoCoord> points = {{48.8566, 2.3522}, {-33.8688, 151.2093}, {0.0, 0.0}};
    for (const GeoCoord &p : points) {
        const ScreenPoint projected = MapProjection::project(p.lat, p.lon, 10.0);
        const GeoCoord back = MapProjection::unproject(projected, 10.0);
        QVERIFY(qAbs(p.lat - back.lat) < 1e-6);
        QVERIFY(qAbs(p.lon - back.lon) < 1e-6);
    }
}

void TestMapProjection::worldIsSquareAndZoomDoublesSize()
{
    QCOMPARE(MapProjection::worldSize(0.0), 256.0);
    QVERIFY(qAbs(MapProjection::worldSize(1.0) - 512.0) < 1e-9);
    const ScreenPoint p = MapProjection::project(10.0, 20.0, 3.0);
    QVERIFY(p.x >= 0.0 && p.x <= MapProjection::worldSize(3.0));
    QVERIFY(p.y >= 0.0 && p.y <= MapProjection::worldSize(3.0));
}

void TestMapProjection::centerPointAppearsAtViewCenter()
{
    const GeoCoord center{20.0, 0.0};
    const ScreenPoint s = MapProjection::toScreen(20.0, 0.0, center, 4.0, 300.0, 500.0);
    QVERIFY(qAbs(s.x - 150.0) < 1e-6);
    QVERIFY(qAbs(s.y - 250.0) < 1e-6);
}

void TestMapProjection::panMovesCenterOppositeToDrag()
{
    const GeoCoord center{20.0, 0.0};
    const GeoCoord after = MapProjection::pan(center, 64.0, 0.0, 4.0);
    QVERIFY(after.lon < center.lon);
    QVERIFY(qAbs(center.lat - after.lat) < 1e-9);
    const GeoCoord down = MapProjection::pan(center, 0.0, 64.0, 4.0);
    QVERIFY(down.lat > center.lat);
}

void TestMapProjection::zoomAroundKeepsAnchorGeoPointUnderAnchor()
{
    const GeoCoord center{48.0, 2.0};
    const double width = 400.0;
    const double height = 600.0;
    const double anchorX = 120.0;
    const double anchorY = 200.0;
    const ScreenPoint pc = MapProjection::project(center.lat, center.lon, 5.0);
    const GeoCoord before = MapProjection::unproject(
        {pc.x - width / 2.0 + anchorX, pc.y - height / 2.0 + anchorY}, 5.0);
    const GeoCoord newCenter = MapProjection::zoomAround(center, 5.0, 7.0, anchorX, anchorY, width, height);
    const ScreenPoint pn = MapProjection::project(newCenter.lat, newCenter.lon, 7.0);
    const GeoCoord after = MapProjection::unproject(
        {pn.x - width / 2.0 + anchorX, pn.y - height / 2.0 + anchorY}, 7.0);
    QVERIFY(qAbs(before.lat - after.lat) < 1e-6);
    QVERIFY(qAbs(before.lon - after.lon) < 1e-6);
}

void TestMapProjection::visibleTilesCoverTheViewport()
{
    const GeoCoord center{48.8566, 2.3522};
    const QVector<MapTile> tiles = MapProjection::visibleTiles(center, 4.0, 320.0, 480.0);
    QVERIFY(!tiles.isEmpty());
    for (const MapTile &tile : tiles)
        QCOMPARE(tile.zoom, 4);
    const auto rect = MapProjection::tileRect(tiles.first(), center, 4.0, 320.0, 480.0);
    QVERIFY(qAbs(rect.second - 256.0) < 1e-6);
    const ScreenPoint p = MapProjection::project(center.lat, center.lon, 4.0);
    const int tx = static_cast<int>(p.x / 256.0);
    const int ty = static_cast<int>(p.y / 256.0);
    QVERIFY(std::any_of(tiles.begin(), tiles.end(), [&](const MapTile &t) {
        return t.x == tx && t.y == ty;
    }));
}

void TestMapProjection::zoomIsClamped()
{
    QCOMPARE(MapProjection::clampZoom(-5.0), 2.0);
    QCOMPARE(MapProjection::clampZoom(99.0), 19.0);
}

QTEST_MAIN(TestMapProjection)
#include "tst_mapprojection.moc"
