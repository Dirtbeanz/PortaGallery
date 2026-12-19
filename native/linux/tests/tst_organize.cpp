#include "organize.h"

#include <QtTest>

static PhotoItem photo(const QString &path, const QString &album, qint64 modified = 1)
{
    PhotoItem item;
    item.path = path;
    item.name = QFileInfo(path).fileName();
    item.album = album;
    item.modifiedAtMs = modified;
    return item;
}

class TestOrganize : public QObject {
    Q_OBJECT

private slots:
    void buildsSortedAlbumsWithCounts();
    void albumPhotosMatchFolder();
    void collectionPhotosKeepLibraryOrder();
    void searchMatchesNameTagsAndComments();
    void favoritesKeepLibraryOrder();
};

void TestOrganize::buildsSortedAlbumsWithCounts()
{
    const QVector<PhotoItem> photos = {
        photo("/lib/root.jpg", ""),
        photo("/lib/Trip/a.jpg", "Trip"),
        photo("/lib/Trip/b.jpg", "Trip"),
        photo("/lib/Album/c.jpg", "Album"),
        photo("/lib/Trip/Day/d.jpg", "Trip/Day"),
    };
    const QVector<Album> albums = Organize::buildAlbums(photos);
    QCOMPARE(albums.size(), 4);
    QStringList names;
    for (const Album &album : albums)
        names << album.name;
    QCOMPARE(names, QStringList({"Album", "Photos", "Trip", "Trip/Day"}));
    QCOMPARE(albums[0].photoCount, 1);
    QCOMPARE(albums[1].path, QString(""));
    QCOMPARE(albums[1].photoCount, 1);
    QCOMPARE(albums[1].coverPhotoPath, QString("/lib/root.jpg"));
    QCOMPARE(albums[2].path, QString("Trip"));
    QCOMPARE(albums[2].photoCount, 2);
    QCOMPARE(albums[2].coverPhotoPath, QString("/lib/Trip/a.jpg"));
    QCOMPARE(albums[3].path, QString("Trip/Day"));
    QVERIFY(Organize::buildAlbums({}).isEmpty());
    QCOMPARE(Organize::albumTitle("Trip/Day"), QString("Day"));
    QCOMPARE(Organize::albumTitle(""), QString("Photos"));
}

void TestOrganize::albumPhotosMatchFolder()
{
    const QVector<PhotoItem> photos = {
        photo("/lib/root.jpg", ""),
        photo("/lib/Trip/a.jpg", "Trip"),
        photo("/lib/Trip/Day/d.jpg", "Trip/Day"),
    };
    const QVector<PhotoItem> trip = Organize::albumPhotos(photos, "Trip");
    QCOMPARE(trip.size(), 1);
    QCOMPARE(trip[0].name, QString("a.jpg"));
    QCOMPARE(Organize::albumPhotos(photos, "").size(), 1);
    QVERIFY(Organize::albumPhotos(photos, "Missing").isEmpty());
}

void TestOrganize::collectionPhotosKeepLibraryOrder()
{
    const QVector<PhotoItem> photos = {
        photo("/lib/a.jpg", ""),
        photo("/lib/b.jpg", ""),
        photo("/lib/c.jpg", ""),
    };
    const QVector<PhotoItem> result = Organize::collectionPhotos(photos, {"/lib/c.jpg", "/lib/a.jpg", "/lib/gone.jpg"});
    QCOMPARE(result.size(), 2);
    QCOMPARE(result[0].name, QString("a.jpg"));
    QCOMPARE(result[1].name, QString("c.jpg"));
    QVERIFY(Organize::collectionPhotos(photos, {}).isEmpty());
}

void TestOrganize::searchMatchesNameTagsAndComments()
{
    const PhotoItem a = photo("/lib/Beach.jpg", "");
    const PhotoItem b = photo("/lib/b.jpg", "");
    const QMap<QString, PhotoNotes> notes = {
        {"/lib/b.jpg", PhotoNotes{{"Family", "2024"}, "Sunset at the pier"}},
    };
    const QVector<PhotoItem> all = {a, b};
    const auto names = [](const QVector<PhotoItem> &items) {
        QStringList out;
        for (const PhotoItem &item : items)
            out << item.name;
        return out;
    };
    QCOMPARE(names(Organize::searchPhotos(all, notes, "beach")), QStringList{"Beach.jpg"});
    QCOMPARE(names(Organize::searchPhotos(all, notes, "FAMILY")), QStringList{"b.jpg"});
    QCOMPARE(names(Organize::searchPhotos(all, notes, "sunset")), QStringList{"b.jpg"});
    QCOMPARE(names(Organize::searchPhotos(all, notes, "  pier ")), QStringList{"b.jpg"});
    QVERIFY(Organize::searchPhotos(all, notes, "zzz").isEmpty());
    QCOMPARE(names(Organize::searchPhotos(all, notes, "   ")), QStringList({"Beach.jpg", "b.jpg"}));
    QCOMPARE(names(Organize::searchPhotos({a}, {}, "")), QStringList{"Beach.jpg"});
    QVERIFY(Organize::searchPhotos({a}, {}, "b.jpg").isEmpty());
}

void TestOrganize::favoritesKeepLibraryOrder()
{
    const PhotoItem a = photo("/lib/a.jpg", "");
    const PhotoItem b = photo("/lib/b.jpg", "");
    const PhotoItem c = photo("/lib/c.jpg", "");
    const QVector<PhotoItem> result = Organize::favoritePhotos({a, b, c}, {"/lib/c.jpg", "/lib/a.jpg"});
    QCOMPARE(result.size(), 2);
    QCOMPARE(result[0].name, QString("a.jpg"));
    QCOMPARE(result[1].name, QString("c.jpg"));
    QVERIFY(Organize::favoritePhotos({a, b, c}, {}).isEmpty());
}

QTEST_MAIN(TestOrganize)
#include "tst_organize.moc"
