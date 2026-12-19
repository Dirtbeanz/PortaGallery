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

QTEST_MAIN(TestExif)
#include "tst_exif.moc"
