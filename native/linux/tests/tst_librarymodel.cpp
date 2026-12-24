#include "librarymodel.h"
#include "gps.h"
#include "nativecache.h"
#include "testdata.h"

#include <QDir>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>

class TestLibraryModel : public QObject {
    Q_OBJECT

private slots:
    void cacheRowsFilterAndMap();
    void appliesDateOverrides();
    void cachedStartupShowsCacheThenRescanUpdates();
    void rescanKeepsMetadata();
    void defaultRescanReusesUnchangedCacheAndRefreshesChanged();
    void defaultScanStoresGpsRowsInNativeCache();
};

static CachedPhoto cachedRow(const QString &path, const QString &name, const QString &album,
                             qint64 modified, bool video = false, double ratio = 1.5,
                             std::optional<qint64> dateTaken = std::nullopt)
{
    CachedPhoto c;
    c.path = path;
    c.name = name;
    c.album = album;
    c.sizeBytes = 100;
    c.modifiedAt = modified;
    c.isVideo = video;
    c.aspectRatio = ratio;
    c.dateTaken = dateTaken;
    return c;
}

void TestLibraryModel::cacheRowsFilterAndMap()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    const QString a = QDir(root).filePath("a.jpg");
    const QString b = QDir(root).filePath("Album/b.mp4");
    const CachedPhoto rowA = cachedRow(a, "a.jpg", "", 500, false, 1.5, 1700000000000LL);
    const CachedPhoto rowB = cachedRow(b, "b.mp4", "Album", 900, true, 2.0);
    const CachedPhoto outside = cachedRow(QDir(QDir::tempPath()).filePath("pg-outside.jpg"), "c.jpg", "other", 100);

    const QVector<PhotoItem> result = LibraryModel::cachedPhotosForRoot({rowA, rowB, outside}, root);
    QCOMPARE(result.size(), 2);
    // Sorted by modified time, newest first, like the scanner.
    QCOMPARE(result[0].name, QString("b.mp4"));
    QCOMPARE(result[1].name, QString("a.jpg"));
    QVERIFY(result[0].isVideo);
    QVERIFY(!result[0].aspectRatioKnown);
    QCOMPARE(result[0].album, QString("Album"));
    QVERIFY(!result[1].isVideo);
    QCOMPARE(result[1].aspectRatio, 1.5);
    QVERIFY(result[1].aspectRatioKnown);
    QCOMPARE(result[1].dateTakenMs.value_or(0), 1700000000000LL);
    const PhotoItem squareCached =
        LibraryModel::photoFromCache(cachedRow("/lib/sq.jpg", "sq.jpg", "", 1, false, 1.0));
    QCOMPARE(squareCached.aspectRatio, 1.0);
    QVERIFY(!squareCached.aspectRatioKnown);

    const CachedPhoto back = LibraryModel::cachedFromPhoto(result[1]);
    QCOMPARE(back.path, a);
    QCOMPARE(back.modifiedAt, 500);
    QCOMPARE(back.dateTaken.value_or(0), 1700000000000LL);
    QCOMPARE(back.ratioVersion, 2);
    QCOMPARE(back.dateVersion, 2);
    QVERIFY(LibraryModel::cachedPhotosForRoot({rowA}, QString()).isEmpty());
}

void TestLibraryModel::appliesDateOverrides()
{
    PhotoItem a = LibraryModel::photoFromCache(cachedRow("/lib/a.jpg", "a.jpg", "", 500, false, 1.5, 100));
    PhotoItem b = LibraryModel::photoFromCache(cachedRow("/lib/b.jpg", "b.jpg", "", 600));
    QVector<PhotoItem> photos{a, b};
    LibraryModel::applyDateOverrides(photos, {{"/lib/a.jpg", 900}});
    QCOMPARE(photos[0].dateTakenMs.value_or(0), 900);
    QVERIFY(!photos[1].dateTakenMs.has_value());
    LibraryModel::applyDateOverrides(photos, {});
    QCOMPARE(photos[0].dateTakenMs.value_or(0), 900);
}

void TestLibraryModel::cachedStartupShowsCacheThenRescanUpdates()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    const QString a = QDir(root).filePath("a.jpg");
    const QString b = QDir(root).filePath("Album/b.jpg");
    const QString d = QDir(root).filePath("d.jpg");

    Database db;
    QVERIFY(db.open(QDir(root).filePath("test.db")));
    QVERIFY(db.savePhotoCache({
        cachedRow(a, "a.jpg", "", 500),
        cachedRow(b, "b.jpg", "Album", 400),
    }));

    auto started = std::make_shared<std::atomic_bool>(false);
    auto release = std::make_shared<std::atomic_bool>(false);
    QVector<PhotoItem> scannedResult = {
        LibraryModel::photoFromCache(cachedRow(a, "a.jpg", "", 500)),
        LibraryModel::photoFromCache(cachedRow(d, "d.jpg", "", 700)),
    };
    LibraryModel model(&db, [started, release, scannedResult](const QString &, bool) {
        started->store(true);
        while (!release->load())
            QThread::msleep(5);
        return scannedResult;
    });
    QSignalSpy photosSpy(&model, &LibraryModel::photosChanged);
    QSignalSpy scanningSpy(&model, &LibraryModel::scanningChanged);

    model.loadCachedAndRescan(root, false);

    // Cached list appears at once, before the scan finishes.
    QCOMPARE(photosSpy.count(), 1);
    QCOMPARE(model.photos().size(), 2);
    QCOMPARE(model.photos()[0].name, QString("a.jpg"));
    QCOMPARE(model.photos()[1].name, QString("b.jpg"));
    QVERIFY(model.isScanning());
    QTRY_VERIFY(started->load());
    QCOMPARE(model.photos().size(), 2);

    release->store(true);
    QTRY_VERIFY(!model.isScanning());
    QCOMPARE(photosSpy.count(), 2);
    QCOMPARE(model.photos().size(), 2);
    QStringList names;
    for (const PhotoItem &p : model.photos())
        names << p.name;
    names.sort();
    QCOMPARE(names, QStringList({"a.jpg", "d.jpg"}));

    QVERIFY(scanningSpy.count() >= 2);
    QCOMPARE(scanningSpy.first().at(0).toBool(), true);
    QCOMPARE(scanningSpy.last().at(0).toBool(), false);

    // The new scan is saved to SQLite for the next startup.
    const QVector<CachedPhoto> saved = db.loadPhotoCache();
    QCOMPARE(saved.size(), 2);
    QStringList savedNames;
    for (const CachedPhoto &p : saved)
        savedNames << p.name;
    savedNames.sort();
    QCOMPARE(savedNames, QStringList({"a.jpg", "d.jpg"}));
}

void TestLibraryModel::rescanKeepsMetadata()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    const QString a = QDir(root).filePath("a.jpg");
    Database db;
    QVERIFY(db.open(QDir(root).filePath("test.db")));
    QVERIFY(db.addFavorite(a, 123));
    QVERIFY(db.saveNotes(a, {"tag"}, "note"));
    QVERIFY(db.setRotationOverride(a, 2));

    LibraryModel model(&db, [a](const QString &, bool) {
        return QVector<PhotoItem>{LibraryModel::photoFromCache(cachedRow(a, "a.jpg", "", 500))};
    });
    model.rescan(root, false);
    QCOMPARE(model.photos().size(), 0);
    QTRY_VERIFY(!model.isScanning());
    QCOMPARE(model.photos().size(), 1);
    QCOMPARE(model.photos()[0].name, QString("a.jpg"));

    QCOMPARE(db.favoritePaths(), QStringList{a});
    QCOMPARE(db.allNotes().value(a).comment, QString("note"));
    QCOMPARE(db.rotationOverrides().value(a), 2);
    QCOMPARE(db.loadPhotoCache().size(), 1);
}

void TestLibraryModel::defaultRescanReusesUnchangedCacheAndRefreshesChanged()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    const QString path = QDir(root).filePath("fake.jpg");
    const QByteArray payload = "not an image";
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(payload), payload.size());
    file.close();

    const QFileInfo info(path);
    CachedPhoto row;
    row.path = path;
    row.name = "fake.jpg";
    row.album = "";
    row.sizeBytes = info.size();
    row.modifiedAt = info.lastModified().toMSecsSinceEpoch();
    row.aspectRatio = 2.5;
    row.dateTaken = 1700000000000LL;

    Database db;
    QVERIFY(db.open(QDir(root).filePath("test.db")));
    QVERIFY(db.savePhotoCache({row}));

    LibraryModel model(&db);
    model.loadCachedAndRescan(root, false);
    QTRY_VERIFY(!model.isScanning());
    QCOMPARE(model.photos().size(), 1);
    QCOMPARE(model.photos()[0].dateTakenMs.value_or(0), 1700000000000LL);
    QCOMPARE(model.photos()[0].aspectRatio, 2.5);

    const QVector<CachedPhoto> saved = db.loadPhotoCache();
    QCOMPARE(saved.size(), 1);
    QCOMPARE(saved[0].ratioVersion, 2);
    QCOMPARE(saved[0].dateVersion, 2);

    QVERIFY(file.open(QIODevice::Append));
    QCOMPARE(file.write("+"), 1);
    file.close();
    model.rescan(root, false);
    QTRY_VERIFY(!model.isScanning());
    QCOMPARE(model.photos().size(), 1);
    QVERIFY(!model.photos()[0].dateTakenMs.has_value());
    QCOMPARE(model.photos()[0].aspectRatio, 1.0);
}

void TestLibraryModel::defaultScanStoresGpsRowsInNativeCache()
{
    QTemporaryDir temp;
    const QString root = QDir(temp.path()).filePath(QStringLiteral("lib"));
    QVERIFY(QDir().mkpath(root));
    const auto writeBytes = [&](const QString &name, const QByteArray &bytes) -> QString {
        const QString path = QDir(root).filePath(name);
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size())
            return QString();
        return path;
    };
    const QString gpsPath = writeBytes(QStringLiteral("gps.jpg"),
                                       TestData::buildJpegHeader(TestData::gpsTiff(), 300, 200));
    const QString plainPath = writeBytes(QStringLiteral("plain.jpg"), TestData::solidJpeg(30, 20));
    const QString pngPath = writeBytes(QStringLiteral("image.png"), QByteArray("not really png", 13));
    QVERIFY(!gpsPath.isEmpty() && !plainPath.isEmpty() && !pngPath.isEmpty());

    Database db;
    QVERIFY(db.open(QDir(temp.path()).filePath(QStringLiteral("test.db"))));
    NativeCache nativeCache;
    QVERIFY(nativeCache.open(QDir(temp.path()).filePath(QStringLiteral("native_cache.db"))));
    LibraryModel model(&db, {}, nullptr, &nativeCache);
    model.rescan(root, false);
    QTRY_VERIFY(!model.isScanning());
    QCOMPARE(model.photos().size(), 3);

    QHash<QString, NativeCacheEntry> rows = nativeCache.load(QStringLiteral("gps"));
    QVERIFY(rows.contains(gpsPath));
    QVERIFY(rows.contains(plainPath));
    QVERIFY(!rows.contains(pngPath));
    const QFileInfo gpsInfo(gpsPath);
    QCOMPARE(rows.value(gpsPath).sizeBytes, gpsInfo.size());
    QCOMPARE(rows.value(gpsPath).modifiedAt, gpsInfo.lastModified().toMSecsSinceEpoch());
    const auto point = Gps::decode(rows.value(gpsPath).value);
    QVERIFY(point.has_value());
    QVERIFY(qAbs(point->lat - 48.8566) < 0.001);
    QVERIFY(qAbs(point->lon - 2.3522) < 0.001);
    QVERIFY(rows.value(plainPath).value.isEmpty());
    QVERIFY(!Gps::decode(rows.value(plainPath).value).has_value());

    // A changed file without GPS replaces its cached row with an empty value.
    {
        QFile f(gpsPath);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        const QByteArray plain = TestData::solidJpeg(60, 40);
        QCOMPARE(f.write(plain), plain.size());
    }
    model.rescan(root, false);
    QTRY_VERIFY(!model.isScanning());
    rows = nativeCache.load(QStringLiteral("gps"));
    QVERIFY(rows.contains(gpsPath));
    QVERIFY(rows.value(gpsPath).value.isEmpty());
    QCOMPARE(rows.value(gpsPath).sizeBytes, QFileInfo(gpsPath).size());
}

QTEST_MAIN(TestLibraryModel)
#include "tst_librarymodel.moc"
