#include "photoinfo.h"
#include "testdata.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class TestPhotoInfo : public QObject {
    Q_OBJECT

private slots:
    void readsJpegExifDetails();
    void readsHeicAndVideoDates();
    void plainImageHasNoExifFields();
};

static QByteArray buildMetadataTiff()
{
    // IFD0 at 8 (5 entries), Exif IFD at 74 (4 entries), GPS IFD at 128
    // (4 entries), values from 182.
    const quint32 makeOff = 182;    // "Canon\0" (6 bytes)
    const quint32 modelOff = 188;   // "EOS R6\0" (7 bytes)
    const quint32 exposureOff = 195; // 1/250
    const quint32 fnumOff = 203;     // 28/10
    const quint32 focalOff = 211;    // 500/10
    const quint32 latOff = 219;      // 51/1, 30/1, 0/1
    const quint32 lonOff = 243;      // 0/1, 7/1, 30/1

    QByteArray t;
    t.append("II");
    TestData::put16(t, 42);
    TestData::put32(t, 8);
    const auto entry = [&](int tag, int type, quint32 count, quint32 value) {
        TestData::put16(t, tag);
        TestData::put16(t, type);
        TestData::put32(t, count);
        TestData::put32(t, value);
    };

    TestData::put16(t, 5);
    entry(0x010F, 2, 6, makeOff);
    entry(0x0110, 2, 7, modelOff);
    entry(0x0112, 3, 1, 1);
    entry(0x8769, 4, 1, 74);
    entry(0x8825, 4, 1, 128);
    TestData::put32(t, 0);

    TestData::put16(t, 4);
    entry(0x829A, 5, 1, exposureOff);
    entry(0x829D, 5, 1, fnumOff);
    entry(0x8827, 3, 1, 400);
    entry(0x920A, 5, 1, focalOff);
    TestData::put32(t, 0);

    TestData::put16(t, 4);
    entry(0x0001, 2, 2, 0x4E); // "N\0"
    entry(0x0002, 5, 3, latOff);
    entry(0x0003, 2, 2, 0x45); // "E\0"
    entry(0x0004, 5, 3, lonOff);
    TestData::put32(t, 0);

    t.append("Canon\0", 6);
    t.append("EOS R6\0", 7);
    TestData::put32(t, 1);
    TestData::put32(t, 250);
    TestData::put32(t, 28);
    TestData::put32(t, 10);
    TestData::put32(t, 500);
    TestData::put32(t, 10);
    TestData::put32(t, 51);
    TestData::put32(t, 1);
    TestData::put32(t, 30);
    TestData::put32(t, 1);
    TestData::put32(t, 0);
    TestData::put32(t, 1);
    TestData::put32(t, 0);
    TestData::put32(t, 1);
    TestData::put32(t, 7);
    TestData::put32(t, 1);
    TestData::put32(t, 30);
    TestData::put32(t, 1);
    return t;
}

static QString writeBytes(const QString &dir, const QString &name, const QByteArray &bytes)
{
    const QString path = QDir(dir).filePath(name);
    QFile f(path);
    if (f.open(QIODevice::WriteOnly))
        f.write(bytes);
    return path;
}

void TestPhotoInfo::readsJpegExifDetails()
{
    QTemporaryDir temp;
    const QByteArray jpeg = TestData::buildJpegHeader(buildMetadataTiff(), 4000, 3000);
    const QString path = writeBytes(temp.path(), "exif.jpg", jpeg);
    const PhotoMetadata meta = PhotoInfo::read(path);
    QCOMPARE(meta.width, 4000);
    QCOMPARE(meta.height, 3000);
    QVERIFY(!meta.dateTakenMs.has_value());
    QCOMPARE(meta.cameraMake, QStringLiteral("Canon"));
    QCOMPARE(meta.cameraModel, QStringLiteral("EOS R6"));
    QCOMPARE(meta.iso, QStringLiteral("400"));
    QCOMPARE(meta.aperture, QStringLiteral("f/2.8"));
    QCOMPARE(meta.shutterSpeed, QStringLiteral("1/250 s"));
    QCOMPARE(meta.focalLength, QStringLiteral("50 mm"));
    QVERIFY(meta.gpsLatitude.has_value());
    QVERIFY(meta.gpsLongitude.has_value());
    QCOMPARE(*meta.gpsLatitude, 51.5);
    QCOMPARE(*meta.gpsLongitude, 0.125);
}

void TestPhotoInfo::readsHeicAndVideoDates()
{
    QTemporaryDir temp;
    const QString heic = writeBytes(temp.path(), "photo.heic",
                                    TestData::heicWithExifDate("2019:07:04 12:34:56"));
    const PhotoMetadata heicMeta = PhotoInfo::read(heic);
    QCOMPARE(heicMeta.dateTakenMs.value_or(0),
             QDateTime(QDate(2019, 7, 4), QTime(12, 34, 56)).toMSecsSinceEpoch());
    QCOMPARE(heicMeta.width, 0);

    TestData::HeicSizeSpec heicSize;
    heicSize.width = 400;
    heicSize.height = 300;
    heicSize.orientation = 6;
    heicSize.date = "2019:07:04 12:34:56";
    const QString sizedHeic = writeBytes(temp.path(), "sized.heic", TestData::heicWithSize(heicSize));
    const PhotoMetadata sizedMeta = PhotoInfo::read(sizedHeic);
    QCOMPARE(sizedMeta.dateTakenMs.value_or(0),
             QDateTime(QDate(2019, 7, 4), QTime(12, 34, 56)).toMSecsSinceEpoch());
    QCOMPARE(sizedMeta.width, 300);
    QCOMPARE(sizedMeta.height, 400);

    TestData::RawTiffSpec raw;
    raw.width = 6000;
    raw.height = 4000;
    raw.orientation = 8;
    const QString rawPath = writeBytes(temp.path(), "photo.dng", TestData::rawTiffWithDimensions(raw));
    const PhotoMetadata rawMeta = PhotoInfo::read(rawPath);
    QCOMPARE(rawMeta.width, 4000);
    QCOMPARE(rawMeta.height, 6000);
    QVERIFY(!rawMeta.dateTakenMs.has_value());

    constexpr qint64 videoUnix = 1700000000LL;
    const QString video = writeBytes(temp.path(), "clip.mp4",
                                     TestData::mp4WithMvhd(quint64(videoUnix) + TestData::Mp4EpochOffset));
    const PhotoMetadata videoMeta = PhotoInfo::read(video);
    QCOMPARE(videoMeta.dateTakenMs.value_or(0), videoUnix * 1000);
}

void TestPhotoInfo::plainImageHasNoExifFields()
{
    QTemporaryDir temp;
    const QString path = writeBytes(temp.path(), "plain.jpg", TestData::solidJpeg(50, 40));
    const PhotoMetadata meta = PhotoInfo::read(path);
    QCOMPARE(meta.width, 50);
    QCOMPARE(meta.height, 40);
    QVERIFY(meta.cameraMake.isEmpty());
    QVERIFY(meta.cameraModel.isEmpty());
    QVERIFY(meta.iso.isEmpty());
    QVERIFY(meta.aperture.isEmpty());
    QVERIFY(meta.shutterSpeed.isEmpty());
    QVERIFY(meta.focalLength.isEmpty());
    QVERIFY(!meta.gpsLatitude.has_value());
    QVERIFY(!PhotoInfo::read(QDir(temp.path()).filePath("missing.jpg")).width);
}

QTEST_MAIN(TestPhotoInfo)
#include "tst_photoinfo.moc"
