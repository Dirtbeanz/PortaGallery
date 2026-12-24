#include "exif.h"
#include "gps.h"
#include "testdata.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>
#include <cmath>

class TestGps : public QObject {
    Q_OBJECT

private slots:
    void readsGpsFromJpegAndRejectsMissingTags();
    void readsSouthWestHemisphere();
    void readsGpsPastTheFirstHeaderRead();
    void largeNonExifSegmentBeforeGpsMarksTruncated();
    void candidateExtensionsMatchAndroid();
    void encodesAndDecodesCacheValues();
};

static QString writeBytes(const QString &dir, const QString &name, const QByteArray &bytes)
{
    const QString path = QDir(dir).filePath(name);
    QFile f(path);
    if (f.open(QIODevice::WriteOnly))
        f.write(bytes);
    return path;
}

static QByteArray buildGpsTiffAt(quint32 gpsIfd)
{
    QByteArray t(int(gpsIfd) + 200, '\0');
    const auto w16 = [&](int pos, int v) {
        t[pos] = char(v & 0xFF);
        t[pos + 1] = char((v >> 8) & 0xFF);
    };
    const auto w32 = [&](int pos, quint32 v) {
        t[pos] = char(v & 0xFF);
        t[pos + 1] = char((v >> 8) & 0xFF);
        t[pos + 2] = char((v >> 16) & 0xFF);
        t[pos + 3] = char((v >> 24) & 0xFF);
    };
    const auto entry = [&](int pos, int tag, int type, quint32 count, quint32 value) {
        w16(pos, tag);
        w16(pos + 2, type);
        w32(pos + 4, count);
        w32(pos + 8, value);
    };
    t[0] = 'I';
    t[1] = 'I';
    w16(2, 42);
    w32(4, 8);
    w16(8, 1);
    entry(10, 0x8825, 4, 1, gpsIfd);
    w32(22, 0);

    const int g = int(gpsIfd);
    const quint32 latOff = gpsIfd + 2 + 4 * 12 + 4;
    const quint32 lonOff = latOff + 24;
    w16(g, 4);
    entry(g + 2, 0x0001, 2, 2, 0x4E);
    entry(g + 14, 0x0002, 5, 3, latOff);
    entry(g + 26, 0x0003, 2, 2, 0x45);
    entry(g + 38, 0x0004, 5, 3, lonOff);
    w32(g + 50, 0);
    const auto rational = [&](quint32 pos, quint32 n, quint32 d) {
        w32(int(pos), n);
        w32(int(pos + 4), d);
    };
    rational(latOff, 48, 1);
    rational(latOff + 8, 51, 1);
    rational(latOff + 16, 24, 1);
    rational(lonOff, 2, 1);
    rational(lonOff + 8, 21, 1);
    rational(lonOff + 16, 8, 1);
    t.resize(int(lonOff + 24));
    return t;
}

void TestGps::readsGpsFromJpegAndRejectsMissingTags()
{
    QTemporaryDir temp;
    const QString withGps = writeBytes(temp.path(), "gps.jpg",
                                       TestData::buildJpegHeader(TestData::gpsTiff(), 300, 200));
    const QString noGps = writeBytes(temp.path(), "plain.jpg", TestData::solidJpeg(30, 20));
    const auto point = Gps::read(withGps);
    QVERIFY(point.has_value());
    QVERIFY(qAbs(point->lat - 48.8566) < 0.001);
    QVERIFY(qAbs(point->lon - 2.3522) < 0.001);
    QVERIFY(!Gps::read(noGps).has_value());
    QVERIFY(!Gps::read(temp.path()).has_value());
    QVERIFY(!Gps::read(QDir(temp.path()).filePath("missing.jpg")).has_value());

    const ImageMetadata meta = Exif::readMetadata(withGps);
    QVERIFY(meta.gps.has_value());
    QVERIFY(!meta.gpsTruncated);
}

void TestGps::readsSouthWestHemisphere()
{
    QTemporaryDir temp;
    const QString path = writeBytes(temp.path(), "sw.jpg",
                                    TestData::buildJpegHeader(TestData::gpsTiff(true), 300, 200));
    const auto point = Gps::read(path);
    QVERIFY(point.has_value());
    QVERIFY(qAbs(point->lat + 48.8566) < 0.001);
    QVERIFY(qAbs(point->lon + 2.3522) < 0.001);
}

void TestGps::readsGpsPastTheFirstHeaderRead()
{
    QTemporaryDir temp;
    const QByteArray tiff = buildGpsTiffAt(70000);
    const QString path = writeBytes(temp.path(), "big-gps.jpg",
                                    TestData::buildJpegHeader(tiff, 300, 200));
    QVERIFY(QFileInfo(path).size() > 65536);

    // The first 64 KB prefix cannot reach the GPS block.
    const ImageMetadata meta = Exif::readMetadata(path);
    QVERIFY(!meta.gps.has_value());
    QVERIFY(meta.gpsTruncated);

    // The map reader retries with a larger prefix only when truncated.
    const auto point = Gps::read(path);
    QVERIFY(point.has_value());
    QVERIFY(qAbs(point->lat - 48.8566) < 0.001);
    QVERIFY(qAbs(point->lon - 2.3522) < 0.001);
}

void TestGps::largeNonExifSegmentBeforeGpsMarksTruncated()
{
    QTemporaryDir temp;
    // A maximum-size APP2 block pushes the EXIF GPS block past 64 KB.
    QByteArray jpeg = TestData::buildJpegHeader(TestData::gpsTiff(), 300, 200);
    QByteArray withIcc = jpeg.left(2);
    withIcc.append(char(0xFF));
    withIcc.append(char(0xE2));
    withIcc.append(char(0xFF));
    withIcc.append(char(0xFF)); // segment length 65535
    withIcc.append(QByteArray(65533, '\0'));
    withIcc.append(jpeg.mid(2));
    const QString path = writeBytes(temp.path(), "icc-gps.jpg", withIcc);
    QVERIFY(QFileInfo(path).size() > 65536);

    const ImageMetadata meta = Exif::readMetadata(path);
    QVERIFY(!meta.gps.has_value());
    QVERIFY(meta.gpsTruncated);

    const auto point = Gps::read(path);
    QVERIFY(point.has_value());
    QVERIFY(qAbs(point->lat - 48.8566) < 0.001);
    QVERIFY(qAbs(point->lon - 2.3522) < 0.001);
}

void TestGps::candidateExtensionsMatchAndroid()
{
    QVERIFY(Gps::isCandidate(QStringLiteral("/a/b.JPG")));
    QVERIFY(Gps::isCandidate(QStringLiteral("/a/b.jpeg")));
    QVERIFY(Gps::isCandidate(QStringLiteral("/a/b.tif")));
    QVERIFY(!Gps::isCandidate(QStringLiteral("/a/b.png")));
    QVERIFY(!Gps::isCandidate(QStringLiteral("/a/b.mp4")));
}

void TestGps::encodesAndDecodesCacheValues()
{
    const auto encoded = Gps::encode(GeoPoint{48.8566, 2.3522});
    QVERIFY(encoded.startsWith(QStringLiteral("48.8566,")));
    QCOMPARE(encoded.count(QLatin1Char(',')), 1);
    const auto decoded = Gps::decode(encoded);
    QVERIFY(decoded.has_value());
    QVERIFY(std::abs(decoded->lat - 48.8566) < 1e-12);
    QVERIFY(std::abs(decoded->lon - 2.3522) < 1e-12);

    const auto negative = Gps::decode(Gps::encode(GeoPoint{-33.8688, -151.2093}));
    QVERIFY(negative.has_value());
    QVERIFY(std::abs(negative->lat + 33.8688) < 1e-12);
    QVERIFY(std::abs(negative->lon + 151.2093) < 1e-12);

    QVERIFY(Gps::encode(std::nullopt).isEmpty());
    QVERIFY(!Gps::decode(QString()).has_value());
    QVERIFY(!Gps::decode(QStringLiteral("abc")).has_value());
    QVERIFY(!Gps::decode(QStringLiteral("1,2,3")).has_value());
    QVERIFY(!Gps::decode(QStringLiteral("91,0")).has_value());
    QVERIFY(!Gps::decode(QStringLiteral("0,181")).has_value());
    QVERIFY(!Gps::decode(QStringLiteral("0,0")).has_value());
    QVERIFY(!Gps::decode(QStringLiteral("nan,1")).has_value());
    QVERIFY(!Gps::decode(QStringLiteral("1,nan")).has_value());
}

QTEST_MAIN(TestGps)
#include "tst_gps.moc"
