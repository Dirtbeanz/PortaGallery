#include "gps.h"
#include "testdata.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class TestGps : public QObject {
    Q_OBJECT

private slots:
    void readsGpsFromJpegAndRejectsMissingTags();
    void candidateExtensionsMatchAndroid();
};

static QByteArray buildGpsTiff()
{
    // IFD0 at 8 (1 entry), GPS IFD at 26 (4 entries), values at 80.
    const quint32 latOff = 80;  // 48/1, 51/1, 24/1 -> 48.856667
    const quint32 lonOff = 104; // 2/1, 21/1, 8/1 -> 2.352222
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

    TestData::put16(t, 1);
    entry(0x8825, 4, 1, 26);
    TestData::put32(t, 0);

    TestData::put16(t, 4);
    entry(0x0001, 2, 2, 0x4E); // "N\0"
    entry(0x0002, 5, 3, latOff);
    entry(0x0003, 2, 2, 0x45); // "E\0"
    entry(0x0004, 5, 3, lonOff);
    TestData::put32(t, 0);

    const auto rational = [&](quint32 n, quint32 d) {
        TestData::put32(t, n);
        TestData::put32(t, d);
    };
    rational(48, 1);
    rational(51, 1);
    rational(24, 1);
    rational(2, 1);
    rational(21, 1);
    rational(8, 1);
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

void TestGps::readsGpsFromJpegAndRejectsMissingTags()
{
    QTemporaryDir temp;
    const QString withGps = writeBytes(temp.path(), "gps.jpg",
                                       TestData::buildJpegHeader(buildGpsTiff(), 300, 200));
    const QString noGps = writeBytes(temp.path(), "plain.jpg", TestData::solidJpeg(30, 20));
    const auto point = Gps::read(withGps);
    QVERIFY(point.has_value());
    QVERIFY(qAbs(point->lat - 48.8566) < 0.001);
    QVERIFY(qAbs(point->lon - 2.3522) < 0.001);
    QVERIFY(!Gps::read(noGps).has_value());
    QVERIFY(!Gps::read(QDir(temp.path()).filePath("missing.jpg")).has_value());
}

void TestGps::candidateExtensionsMatchAndroid()
{
    QVERIFY(Gps::isCandidate(QStringLiteral("/a/b.JPG")));
    QVERIFY(Gps::isCandidate(QStringLiteral("/a/b.jpeg")));
    QVERIFY(Gps::isCandidate(QStringLiteral("/a/b.tif")));
    QVERIFY(!Gps::isCandidate(QStringLiteral("/a/b.png")));
    QVERIFY(!Gps::isCandidate(QStringLiteral("/a/b.mp4")));
}

QTEST_MAIN(TestGps)
#include "tst_gps.moc"
