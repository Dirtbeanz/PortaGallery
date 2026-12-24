#include "mediatypes.h"
#include "scanner.h"
#include "testdata.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

class TestScanner : public QObject {
    Q_OBJECT

private slots:
    void mediaTypesMatchSpec();
    void scansAndGroupsAlbums();
    void hiddenAndNomediaRules();
    void skipsSymlinks();
    void readsHeicAndVideoDates();
    void readsHeicAndRawAspectRatios();
    void marksAspectRatioKnownOnlyWhenDimensionsRead();
    void reusesUnchangedCacheAndReadsChangedFile();
};

static void touch(const QString &path)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("x");
}

void TestScanner::mediaTypesMatchSpec()
{
    QVERIFY(MediaTypes::isSupported("x.jpg"));
    QVERIFY(MediaTypes::isSupported("x.HEIC"));
    QVERIFY(MediaTypes::isSupported("x.cr3"));
    QVERIFY(MediaTypes::isSupported("x.mp4"));
    QVERIFY(!MediaTypes::isSupported("x.pdf"));
    QVERIFY(!MediaTypes::isSupported("noext"));
    QVERIFY(MediaTypes::isVideoPath("x.MOV"));
    QVERIFY(!MediaTypes::isVideoPath("x.jpg"));
    QVERIFY(MediaTypes::isRawPath("x.dng"));
}

void TestScanner::scansAndGroupsAlbums()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    touch(QDir(root).filePath("a.jpg"));
    touch(QDir(root).filePath("b.png"));
    touch(QDir(root).filePath("ignore.txt"));
    touch(QDir(root).filePath("Vacation/beach.jpg"));
    touch(QDir(root).filePath("Vacation/Day/clip.mp4"));

    const auto photos = Scanner(false).scan(root);
    QCOMPARE(photos.size(), 4);
    QStringList names, albums;
    for (const PhotoItem &p : photos) {
        names << p.name;
        albums << p.album;
        QVERIFY(p.path.startsWith(root));
    }
    QVERIFY(names.contains("beach.jpg"));
    QVERIFY(!names.contains("ignore.txt"));
    QVERIFY(albums.contains("Vacation"));
    QVERIFY(albums.contains("Vacation/Day"));
    QVERIFY(albums.contains(""));
    for (const PhotoItem &p : photos)
        if (p.name == "clip.mp4")
            QVERIFY(p.isVideo);
}

void TestScanner::hiddenAndNomediaRules()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    touch(QDir(root).filePath("a.jpg"));
    touch(QDir(root).filePath(".hidden.jpg"));
    touch(QDir(root).filePath(".hiddenDir/secret.jpg"));
    touch(QDir(root).filePath(".trash/old.jpg"));
    touch(QDir(root).filePath("Private/.nomedia"));
    touch(QDir(root).filePath("Private/pic.jpg"));

    const auto normal = Scanner(false).scan(root);
    QCOMPARE(normal.size(), 1);
    QCOMPARE(normal[0].name, QString("a.jpg"));

    const auto shown = Scanner(true).scan(root);
    QStringList names;
    for (const PhotoItem &p : shown)
        names << p.name;
    QVERIFY(names.contains("a.jpg"));
    QVERIFY(names.contains(".hidden.jpg"));
    QVERIFY(names.contains("secret.jpg"));
    QVERIFY(names.contains("pic.jpg"));
    QVERIFY(!names.contains("old.jpg"));
}

void TestScanner::skipsSymlinks()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    touch(QDir(root).filePath("a.jpg"));
    const QString outside = QDir(root).filePath("outside");
    touch(QDir(outside).filePath("real.jpg"));
    QVERIFY(QFile::link(QDir(outside).filePath("real.jpg"), QDir(root).filePath("link.jpg")));
    QVERIFY(QDir(outside).exists());

    const auto photos = Scanner(false).scan(root);
    QStringList names;
    for (const PhotoItem &p : photos)
        names << p.name;
    QVERIFY(names.contains("a.jpg"));
    QVERIFY(!names.contains("link.jpg"));
}

void TestScanner::readsHeicAndVideoDates()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    const auto writeBytes = [&](const QString &name, const QByteArray &bytes) {
        QFile f(QDir(root).filePath(name));
        QVERIFY(f.open(QIODevice::WriteOnly));
        QCOMPARE(f.write(bytes), bytes.size());
    };
    writeBytes("photo.heic", TestData::heicWithExifDate("2019:07:04 12:34:56"));
    constexpr qint64 videoUnix = 1700000000LL;
    writeBytes("clip.mp4", TestData::mp4WithMvhd(quint64(videoUnix) + TestData::Mp4EpochOffset));
    writeBytes("plain.jpg", TestData::solidJpeg(40, 30));

    const auto photos = Scanner(false).scan(root);
    QCOMPARE(photos.size(), 3);
    const qint64 heicMs = QDateTime(QDate(2019, 7, 4), QTime(12, 34, 56)).toMSecsSinceEpoch();
    for (const PhotoItem &p : photos) {
        if (p.name == "photo.heic") {
            QVERIFY(!p.isVideo);
            QCOMPARE(p.dateTakenMs.value_or(0), heicMs);
        } else if (p.name == "clip.mp4") {
            QVERIFY(p.isVideo);
            QCOMPARE(p.dateTakenMs.value_or(0), videoUnix * 1000);
        } else if (p.name == "plain.jpg") {
            QVERIFY(!p.dateTakenMs.has_value());
        }
    }
}

void TestScanner::readsHeicAndRawAspectRatios()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    const auto writeBytes = [&](const QString &name, const QByteArray &bytes) {
        QFile f(QDir(root).filePath(name));
        QVERIFY(f.open(QIODevice::WriteOnly));
        QCOMPARE(f.write(bytes), bytes.size());
    };
    TestData::HeicSizeSpec heic;
    heic.width = 400;
    heic.height = 300;
    heic.orientation = 6;
    writeBytes("rot.heic", TestData::heicWithSize(heic));
    TestData::RawTiffSpec raw;
    raw.width = 6000;
    raw.height = 4000;
    writeBytes("raw.dng", TestData::rawTiffWithDimensions(raw));
    writeBytes("plain.jpg", TestData::solidJpeg(40, 30));

    const auto photos = Scanner(false).scan(root);
    QCOMPARE(photos.size(), 3);
    int checked = 0;
    for (const PhotoItem &p : photos) {
        if (p.name == "rot.heic") {
            QVERIFY(qAbs(p.aspectRatio - 0.75) < 0.001);
            QVERIFY(p.aspectRatioKnown);
            ++checked;
        } else if (p.name == "raw.dng") {
            QVERIFY(qAbs(p.aspectRatio - 1.5) < 0.001);
            QVERIFY(p.aspectRatioKnown);
            ++checked;
        } else if (p.name == "plain.jpg") {
            QVERIFY(qAbs(p.aspectRatio - 4.0 / 3.0) < 0.001);
            QVERIFY(p.aspectRatioKnown);
            ++checked;
        }
    }
    QCOMPARE(checked, 3);
}

void TestScanner::marksAspectRatioKnownOnlyWhenDimensionsRead()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    {
        QFile jpg(QDir(root).filePath("square.jpg"));
        QVERIFY(jpg.open(QIODevice::WriteOnly));
        const QByteArray data = TestData::solidJpeg(40, 40);
        QCOMPARE(jpg.write(data), data.size());
    }
    touch(QDir(root).filePath("unknown.png"));

    const auto photos = Scanner(false).scan(root);
    QCOMPARE(photos.size(), 2);
    for (const PhotoItem &p : photos) {
        if (p.name == "square.jpg") {
            QCOMPARE(p.aspectRatio, 1.0);
            QVERIFY(p.aspectRatioKnown);
        } else if (p.name == "unknown.png") {
            QCOMPARE(p.aspectRatio, 1.0);
            QVERIFY(!p.aspectRatioKnown);
        }
    }
}

void TestScanner::reusesUnchangedCacheAndReadsChangedFile()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    const QString path = QDir(root).filePath("plain.jpg");
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    const QByteArray jpeg = TestData::solidJpeg(40, 30);
    QCOMPARE(f.write(jpeg), jpeg.size());
    f.close();

    const QFileInfo info(path);
    PhotoItem cached;
    cached.path = path;
    cached.sizeBytes = info.size();
    cached.modifiedAtMs = info.lastModified().toMSecsSinceEpoch();
    cached.isVideo = false;
    cached.aspectRatio = 2.5;
    cached.aspectRatioKnown = true;
    cached.dateTakenMs = 123456789LL;
    QHash<QString, PhotoItem> cache;
    cache.insert(path, cached);

    const auto reused = Scanner(false).scan(root, cache);
    QCOMPARE(reused.size(), 1);
    QCOMPARE(reused[0].dateTakenMs.value_or(0), 123456789LL);
    QCOMPARE(reused[0].aspectRatio, 2.5);
    QVERIFY(reused[0].aspectRatioKnown);

    QVERIFY(f.open(QIODevice::Append));
    QCOMPARE(f.write("x"), 1);
    f.close();
    const auto fresh = Scanner(false).scan(root, cache);
    QCOMPARE(fresh.size(), 1);
    QVERIFY(!fresh[0].dateTakenMs.has_value());
    QVERIFY(qAbs(fresh[0].aspectRatio - 4.0 / 3.0) < 0.001);
    QVERIFY(fresh[0].aspectRatioKnown);
}

QTEST_MAIN(TestScanner)
#include "tst_scanner.moc"
