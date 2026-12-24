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
    void readsHeicDimensions();
    void readsRawTiffDimensions();
    void readsGpsInMetadata();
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

void TestExif::readsHeicDimensions()
{
    QTemporaryDir temp;
    const auto dimsFor = [&](const TestData::HeicSizeSpec &spec) -> Dimensions {
        const QByteArray bytes = TestData::heicWithSize(spec);
        const QString path = writeBytes(temp.path(), QStringLiteral("size.heic"), bytes);
        const Dimensions fromBytes = Exif::dimensionsFromHeic(bytes);
        const Dimensions fromFile = Exif::readDimensions(path);
        if (fromBytes.width != fromFile.width || fromBytes.height != fromFile.height)
            return {-1, -1};
        return fromFile;
    };

    TestData::HeicSizeSpec plain;
    plain.width = 400;
    plain.height = 300;
    Dimensions d = dimsFor(plain);
    QCOMPARE(d.width, 400);
    QCOMPARE(d.height, 300);

    TestData::HeicSizeSpec rotated = plain;
    rotated.orientation = 6;
    d = dimsFor(rotated);
    QCOMPARE(d.width, 300);
    QCOMPARE(d.height, 400);

    rotated.orientation = 3;
    rotated.width = 400;
    rotated.height = 300;
    d = dimsFor(rotated);
    QCOMPARE(d.width, 400);
    QCOMPARE(d.height, 300);

    TestData::HeicSizeSpec irot = plain;
    irot.irot = 1;
    d = dimsFor(irot);
    QCOMPARE(d.width, 300);
    QCOMPARE(d.height, 400);

    irot.irot = 2;
    d = dimsFor(irot);
    QCOMPARE(d.width, 400);
    QCOMPARE(d.height, 300);

    // EXIF orientation and irot both quarter-turn: swap only once.
    TestData::HeicSizeSpec both = plain;
    both.orientation = 6;
    both.irot = 1;
    d = dimsFor(both);
    QCOMPARE(d.width, 300);
    QCOMPARE(d.height, 400);

    // ipma links the primary item to the second ispe, skipping the decoy.
    TestData::HeicSizeSpec mapped = plain;
    mapped.decoyWidth = 100;
    mapped.decoyHeight = 50;
    mapped.orientation = 8;
    d = dimsFor(mapped);
    QCOMPARE(d.width, 300);
    QCOMPARE(d.height, 400);

    // The Exif item sits past a large padding in the 1 MB header read.
    TestData::HeicSizeSpec padded = plain;
    padded.width = 640;
    padded.height = 480;
    padded.orientation = 6;
    padded.extraPad = 128 * 1024;
    d = dimsFor(padded);
    QCOMPARE(d.width, 480);
    QCOMPARE(d.height, 640);

    QVERIFY(!Exif::dimensionsFromHeic(TestData::heicWithExifDate("2019:07:04 12:34:56")).isValid());
    QVERIFY(!Exif::dimensionsFromHeic(TestData::heicWithSize(TestData::HeicSizeSpec{})).isValid());
    QVERIFY(!Exif::dimensionsFromHeic(TestData::heicWithSize(plain).left(20)).isValid());
}

void TestExif::readsRawTiffDimensions()
{
    QTemporaryDir temp;
    const auto dimsFor = [&](const TestData::RawTiffSpec &spec, const QString &name) -> Dimensions {
        const QByteArray bytes = TestData::rawTiffWithDimensions(spec);
        const QString path = writeBytes(temp.path(), name, bytes);
        const Dimensions fromBytes = Exif::dimensionsFromTiffRaw(bytes);
        const Dimensions fromFile = Exif::readDimensions(path);
        if (fromBytes.width != fromFile.width || fromBytes.height != fromFile.height)
            return {-1, -1};
        return fromFile;
    };

    TestData::RawTiffSpec dng;
    dng.width = 6000;
    dng.height = 4000;
    Dimensions d = dimsFor(dng, "photo.dng");
    QCOMPARE(d.width, 6000);
    QCOMPARE(d.height, 4000);

    TestData::RawTiffSpec portrait = dng;
    portrait.orientation = 6;
    d = dimsFor(portrait, "portrait.cr2");
    QCOMPARE(d.width, 4000);
    QCOMPARE(d.height, 6000);

    TestData::RawTiffSpec big = dng;
    big.bigEndian = true;
    d = dimsFor(big, "big.nef");
    QCOMPARE(d.width, 6000);
    QCOMPARE(d.height, 4000);

    // DNG: IFD0 holds a small preview, the SubIFD holds the full-size raw.
    TestData::RawTiffSpec sub;
    sub.width = 160;
    sub.height = 120;
    sub.subWidth = 6000;
    sub.subHeight = 4000;
    sub.orientation = 8;
    d = dimsFor(sub, "full.dng");
    QCOMPARE(d.width, 4000);
    QCOMPARE(d.height, 6000);

    // Exif PixelX/Y dimensions are used when ImageWidth/Length are absent.
    TestData::RawTiffSpec exif;
    exif.exifWidth = 3000;
    exif.exifHeight = 2000;
    d = dimsFor(exif, "exif.arw");
    QCOMPARE(d.width, 3000);
    QCOMPARE(d.height, 2000);

    TestData::RawTiffSpec orf;
    orf.width = 4640;
    orf.height = 3472;
    orf.orfMagic = true;
    d = dimsFor(orf, "photo.orf");
    QCOMPARE(d.width, 4640);
    QCOMPARE(d.height, 3472);

    TestData::RawTiffSpec noSize;
    noSize.orientation = 6;
    QVERIFY(!dimsFor(noSize, "empty.dng").isValid());

    const QString plain = writeBytes(temp.path(), "plain.png", QByteArray("\x89PNG\r\n\x1a\n", 8));
    QVERIFY(!Exif::readDimensions(plain).isValid());
    QVERIFY(!Exif::readDimensions(QDir(temp.path()).filePath("missing.dng")).isValid());
}

void TestExif::readsGpsInMetadata()
{
    QTemporaryDir temp;
    const QString path = writeBytes(temp.path(), "gps.jpg",
                                    TestData::buildJpegHeader(TestData::gpsTiff(), 300, 200));
    const ImageMetadata meta = Exif::readMetadata(path);
    QVERIFY(meta.gps.has_value());
    QVERIFY(qAbs(meta.gps->lat - 48.8566) < 0.001);
    QVERIFY(qAbs(meta.gps->lon - 2.3522) < 0.001);
    QVERIFY(!meta.gpsTruncated);
    QVERIFY(Exif::parseJpegGps(TestData::buildJpegHeader(TestData::gpsTiff(true), 300, 200)).has_value());

    const QString plain = writeBytes(temp.path(), "plain.jpg", TestData::solidJpeg(30, 20));
    const ImageMetadata plainMeta = Exif::readMetadata(plain);
    QVERIFY(!plainMeta.gps.has_value());
    QVERIFY(!plainMeta.gpsTruncated);
}

QTEST_MAIN(TestExif)
#include "tst_exif.moc"
