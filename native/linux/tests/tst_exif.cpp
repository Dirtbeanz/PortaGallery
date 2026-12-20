#include "exif.h"
#include "testdata.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class TestExif : public QObject {
    Q_OBJECT

private slots:
    void readsDatePriorityOrder();
    void readsOrientationAndSwapsDimensions();
    void readsEmbeddedThumbnail();
    void rejectsInvalidDates();
    void readsHeicDate();
    void rejectsBadHeicDates();
};

static qint64 localMs(int y, int mo, int d, int h, int mi, int s)
{
    return QDateTime(QDate(y, mo, d), QTime(h, mi, s)).toMSecsSinceEpoch();
}

static QString writeBytes(const QString &dir, const QString &name, const QByteArray &bytes)
{
    const QString path = QDir(dir).filePath(name);
    QFile f(path);
    if (f.open(QIODevice::WriteOnly))
        f.write(bytes);
    return path;
}

void TestExif::readsDatePriorityOrder()
{
    QTemporaryDir temp;
    TestData::ExifSpec all;
    all.original = "2024:03:08 10:00:00";
    all.digitized = "2024:03:09 10:00:00";
    all.modification = "2024:03:10 10:00:00";
    const QString p1 = writeBytes(temp.path(), "all.jpg", TestData::buildJpegHeader(TestData::buildTiff(all), 400, 300));
    QCOMPARE(Exif::readDateTaken(p1).value_or(0), localMs(2024, 3, 8, 10, 0, 0));

    TestData::ExifSpec noOrig;
    noOrig.digitized = "2024:03:09 11:30:00";
    noOrig.modification = "2024:03:10 10:00:00";
    const QString p2 = writeBytes(temp.path(), "dig.jpg", TestData::buildJpegHeader(TestData::buildTiff(noOrig), 400, 300));
    QCOMPARE(Exif::readDateTaken(p2).value_or(0), localMs(2024, 3, 9, 11, 30, 0));

    TestData::ExifSpec onlyMod;
    onlyMod.modification = "2024:03:10 10:00:00";
    const QString p3 = writeBytes(temp.path(), "mod.jpg", TestData::buildJpegHeader(TestData::buildTiff(onlyMod), 400, 300));
    QCOMPARE(Exif::readDateTaken(p3).value_or(0), localMs(2024, 3, 10, 10, 0, 0));
}

void TestExif::readsOrientationAndSwapsDimensions()
{
    QTemporaryDir temp;
    TestData::ExifSpec spec;
    spec.orientation = 6;
    const QString path = writeBytes(temp.path(), "rot.jpg", TestData::buildJpegHeader(TestData::buildTiff(spec), 400, 300));
    QCOMPARE(Exif::readOrientation(path), 6);
    const Dimensions dims = Exif::readDimensions(path);
    QCOMPARE(dims.width, 300);
    QCOMPARE(dims.height, 400);
    const QByteArray header = TestData::buildJpegHeader(TestData::buildTiff(spec), 400, 300);
    QCOMPARE(Exif::jpegDimensionsRaw(header).width, 400);
}

void TestExif::readsEmbeddedThumbnail()
{
    QTemporaryDir temp;
    TestData::ExifSpec spec;
    spec.orientation = 3;
    const QByteArray thumb = TestData::solidJpeg(200, 120);
    spec.embeddedThumbnail = thumb;
    const QString path = writeBytes(temp.path(), "thumb.jpg", TestData::buildJpegHeader(TestData::buildTiff(spec), 1200, 800));
    const auto embedded = Exif::readEmbeddedThumbnail(path);
    QVERIFY(embedded.has_value());
    QCOMPARE(embedded->width, 200);
    QCOMPARE(embedded->height, 120);
    QCOMPARE(embedded->orientation, 3);
    QCOMPARE(embedded->bytes, thumb);
}

void TestExif::rejectsInvalidDates()
{
    QTemporaryDir temp;
    TestData::ExifSpec bad;
    bad.original = "2024:13:40 25:61:00";
    const QString path = writeBytes(temp.path(), "bad.jpg", TestData::buildJpegHeader(TestData::buildTiff(bad), 100, 100));
    QVERIFY(!Exif::readDateTaken(path).has_value());
    const QString plain = writeBytes(temp.path(), "plain.jpg", TestData::solidJpeg(50, 50));
    QVERIFY(!Exif::readDateTaken(plain).has_value());
    QCOMPARE(Exif::readOrientation(plain), 1);
}

void TestExif::readsHeicDate()
{
    QTemporaryDir temp;
    const QByteArray heic = TestData::heicWithExifDate("2019:07:04 12:34:56");
    const QString path = writeBytes(temp.path(), "photo.heic", heic);
    QVERIFY(Exif::isHeic(heic));
    QCOMPARE(Exif::readHeicDate(path).value_or(0), localMs(2019, 7, 4, 12, 34, 56));
    QCOMPARE(Exif::readDateTaken(path).value_or(0), localMs(2019, 7, 4, 12, 34, 56));

    // An Exif item past the 1 MB header prefix is read from its offset.
    const QString large = writeBytes(temp.path(), "large.heic",
                                     TestData::heicWithExifDate("2021:03:04 05:06:07", 1024 * 1024));
    QCOMPARE(Exif::readDateTaken(large).value_or(0), localMs(2021, 3, 4, 5, 6, 7));

    const QString heif = writeBytes(temp.path(), "photo.heif", heic);
    QCOMPARE(Exif::readDateTaken(heif).value_or(0), localMs(2019, 7, 4, 12, 34, 56));
}

void TestExif::rejectsBadHeicDates()
{
    QTemporaryDir temp;
    const QString badDate = writeBytes(temp.path(), "bad.heic",
                                       TestData::heicWithExifDate("2019:13:40 25:61:00"));
    QVERIFY(!Exif::readDateTaken(badDate).has_value());

    const QByteArray ftypOnlyBytes = TestData::heicWithExifDate("2019:07:04 12:34:56").left(20);
    QVERIFY(Exif::isHeic(ftypOnlyBytes));
    const QString ftypOnly = writeBytes(temp.path(), "ftyp.heic", ftypOnlyBytes);
    QVERIFY(!Exif::readHeicDate(ftypOnly).has_value());

    const QString plain = writeBytes(temp.path(), "plain.heic", QByteArray("not heic", 8));
    QVERIFY(!Exif::readHeicDate(plain).has_value());
    QVERIFY(!Exif::readDateTaken(plain).has_value());
    QVERIFY(!Exif::readHeicDate(QDir(temp.path()).filePath("missing.heic")).has_value());
}

QTEST_MAIN(TestExif)
#include "tst_exif.moc"
