#include "mapclusters.h"

#include <QtTest>
#include <cmath>

class TestMapClusters : public QObject {
    Q_OBJECT

private slots:
    void nearbyPhotosGroupAtLowZoom();
    void zoomingInSpreadsPhotos();
    void sameSpotStaysGroupedAtMaxZoom();
    void pointsOutsideViewAreSkipped();
    void firstPhotoLeadsCluster();
    void interleavedMergesKeepLeaderScreensAligned();
};

static MapPhoto makePhoto(const QString &name, double lat, double lon)
{
    MapPhoto point;
    point.photo.path = QStringLiteral("/lib/%1").arg(name);
    point.photo.name = name;
    point.lat = lat;
    point.lon = lon;
    return point;
}

void TestMapClusters::nearbyPhotosGroupAtLowZoom()
{
    // Two points about 0.01 degrees apart: close together at zoom 6, far at zoom 14.
    const QVector<MapPhoto> points = {
        makePhoto(QStringLiteral("a.jpg"), 48.8566, 2.3522),
        makePhoto(QStringLiteral("b.jpg"), 48.8666, 2.3522),
    };
    const GeoCoord center{48.86, 2.35};
    const QVector<MapCluster> low = MapClusters::build(points, center, 4.0, 800.0, 600.0);
    QCOMPARE(low.size(), 1);
    QCOMPARE(low.first().count(), 2);
    QCOMPARE(low.first().memberIndices.size(), 2);
    QCOMPARE(low.first().leaderIndex, 0);
    QVERIFY(qAbs(low.first().pos.x - 400.0) < 30.0);
}

void TestMapClusters::zoomingInSpreadsPhotos()
{
    const QVector<MapPhoto> points = {
        makePhoto(QStringLiteral("a.jpg"), 48.8566, 2.3522),
        makePhoto(QStringLiteral("b.jpg"), 48.8566, 2.3622),
    };
    const GeoCoord center{48.8566, 2.3572};
    const QVector<MapCluster> high = MapClusters::build(points, center, 15.0, 800.0, 600.0);
    QCOMPARE(high.size(), 2);
    QCOMPARE(high[0].count(), 1);
    QCOMPARE(high[1].count(), 1);
    QVERIFY(std::abs(high[0].pos.x - high[1].pos.x) > 56.0);
}

void TestMapClusters::sameSpotStaysGroupedAtMaxZoom()
{
    const QVector<MapPhoto> points = {
        makePhoto(QStringLiteral("a.jpg"), 10.0, 20.0),
        makePhoto(QStringLiteral("b.jpg"), 10.0, 20.0),
        makePhoto(QStringLiteral("c.jpg"), 10.0, 20.00001),
    };
    const GeoCoord center{10.0, 20.0};
    const QVector<MapCluster> clusters =
        MapClusters::build(points, center, 19.0, 800.0, 600.0);
    QCOMPARE(clusters.size(), 1);
    QCOMPARE(clusters.first().count(), 3);
}

void TestMapClusters::pointsOutsideViewAreSkipped()
{
    const QVector<MapPhoto> points = {
        makePhoto(QStringLiteral("near.jpg"), 48.8566, 2.3522),
        makePhoto(QStringLiteral("far.jpg"), -33.8688, 151.2093),
    };
    const GeoCoord center{48.8566, 2.3522};
    const QVector<MapCluster> clusters =
        MapClusters::build(points, center, 8.0, 800.0, 600.0);
    QCOMPARE(clusters.size(), 1);
    QCOMPARE(clusters.first().leaderIndex, 0);
}

void TestMapClusters::firstPhotoLeadsCluster()
{
    const QVector<MapPhoto> points = {
        makePhoto(QStringLiteral("a.jpg"), 48.8566, 2.3522),
        makePhoto(QStringLiteral("b.jpg"), 48.8567, 2.3523),
        makePhoto(QStringLiteral("c.jpg"), 48.8566, 2.3522),
    };
    const GeoCoord center{48.8566, 2.3522};
    const QVector<MapCluster> clusters =
        MapClusters::build(points, center, 12.0, 800.0, 600.0);
    QCOMPARE(clusters.size(), 1);
    QCOMPARE(clusters.first().leaderIndex, 0);
    QCOMPARE(clusters.first().memberIndices, QVector<int>({0, 1, 2}));
}

void TestMapClusters::interleavedMergesKeepLeaderScreensAligned()
{
    // Five far-apart groups. After photo 4 merges into cluster 0, cluster and
    // photo indices differ. Photo 6 merges into the last cluster (photo 5).
    const QVector<MapPhoto> points = {
        makePhoto(QStringLiteral("a.jpg"), 0.0, -1.6),
        makePhoto(QStringLiteral("b.jpg"), 0.0, -1.2),
        makePhoto(QStringLiteral("c.jpg"), 0.0, -0.8),
        makePhoto(QStringLiteral("d.jpg"), 0.0, -0.4),
        makePhoto(QStringLiteral("e.jpg"), 0.0, -1.6),
        makePhoto(QStringLiteral("f.jpg"), 0.0, 0.4),
        makePhoto(QStringLiteral("g.jpg"), 0.0, 0.42),
    };
    const QVector<MapCluster> clusters =
        MapClusters::build(points, GeoCoord{0.0, 0.0}, 8.0, 800.0, 600.0);
    QCOMPARE(clusters.size(), 5);
    QCOMPARE(clusters[0].leaderIndex, 0);
    QCOMPARE(clusters[0].memberIndices, QVector<int>({0, 4}));
    QCOMPARE(clusters[4].leaderIndex, 5);
    QCOMPARE(clusters[4].memberIndices, QVector<int>({5, 6}));
    QVERIFY(std::abs(clusters[4].pos.x - clusters[3].pos.x) > 56.0);
}

QTEST_MAIN(TestMapClusters)
#include "tst_mapclusters.moc"
