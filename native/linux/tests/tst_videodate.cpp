#include "testdata.h"
#include "videodate.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class TestVideoDate : public QObject {
    Q_OBJECT

private slots:
    void parsesCreationTimeFromWindow();
    void readsVersion0AndVersion1CreationTimes();
    void findsMvhdInTailWindow();
    void ignoresZeroOutOfRangeAndHighWord();
    void nonMp4AndMissingFileReturnNull();
};

static constexpr qint64 Unix2023 = 1700000000LL;

static QString writeBytes(const QString &dir, const QString &name, const QByteArray &bytes)
{
    const QString path = QDir(dir).filePath(name);
    QFile f(path);
    if (f.open(QIODevice::WriteOnly))
        f.write(bytes);
    return path;
}

void TestVideoDate::parsesCreationTimeFromWindow()
{
    const quint64 mp4Seconds = quint64(Unix2023) + TestData::Mp4EpochOffset;
    const QByteArray window = TestData::mp4WithMvhd(mp4Seconds);
    QCOMPARE(VideoDate::parseCreationTime(window).value_or(0), Unix2023 * 1000);
    QVERIFY(!VideoDate::parseCreationTime(QByteArray(64, '\x07')).has_value());
}

void TestVideoDate::readsVersion0AndVersion1CreationTimes()
{
    QTemporaryDir temp;
    const quint64 mp4Seconds = quint64(Unix2023) + TestData::Mp4EpochOffset;
    const QString v0 = writeBytes(temp.path(), "clip.mp4", TestData::mp4WithMvhd(mp4Seconds));
    const QString v1 = writeBytes(temp.path(), "clip.mov", TestData::mp4WithMvhd(mp4Seconds, 1));
    QCOMPARE(VideoDate::readDateTaken(v0).value_or(0), Unix2023 * 1000);
    QCOMPARE(VideoDate::readDateTaken(v1).value_or(0), Unix2023 * 1000);
}

void TestVideoDate::findsMvhdInTailWindow()
{
    QTemporaryDir temp;
    const quint64 mp4Seconds = quint64(Unix2023) + TestData::Mp4EpochOffset;
    const QString path = writeBytes(temp.path(), "large.mp4",
                                    TestData::mp4WithMvhd(mp4Seconds, 0, 300000));
    QCOMPARE(VideoDate::readDateTaken(path).value_or(0), Unix2023 * 1000);
}

void TestVideoDate::ignoresZeroOutOfRangeAndHighWord()
{
    QTemporaryDir temp;
    const QString zero = writeBytes(temp.path(), "zero.mp4", TestData::mp4WithMvhd(0));
    QVERIFY(!VideoDate::readDateTaken(zero).has_value());

    // 1980-01-01 UTC is before the 1990 lower limit.
    const QString old = writeBytes(temp.path(), "old.mp4",
                                   TestData::mp4WithMvhd(315532800ULL + TestData::Mp4EpochOffset));
    QVERIFY(!VideoDate::readDateTaken(old).has_value());

    const quint64 mp4Seconds = quint64(Unix2023) + TestData::Mp4EpochOffset;
    const QString highWord = writeBytes(temp.path(), "high.mov",
                                        TestData::mp4WithMvhd((1ULL << 32) | mp4Seconds, 1));
    QVERIFY(!VideoDate::readDateTaken(highWord).has_value());
}

void TestVideoDate::nonMp4AndMissingFileReturnNull()
{
    QTemporaryDir temp;
    const QString jpg = writeBytes(temp.path(), "photo.jpg", TestData::solidJpeg(10, 10));
    QVERIFY(!VideoDate::readDateTaken(jpg).has_value());
    QVERIFY(!VideoDate::readDateTaken(QDir(temp.path()).filePath("missing.mp4")).has_value());
}

QTEST_MAIN(TestVideoDate)
#include "tst_videodate.moc"
