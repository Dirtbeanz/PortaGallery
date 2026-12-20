#include "transfer.h"
#include "testdata.h"

#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTime>
#include <QtTest>

class TestTransfer : public QObject {
    Q_OBJECT

private slots:
    void importCopiesFileAndStampsCaptureDate();
    void importUsesSubFolderAndUniqueName();
    void importFallsBackToSourceModifiedTime();
    void importStampsHeicAndVideoDates();
    void exportNeverOverwritesExistingFile();
};

static void writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(data);
}

static QByteArray jpegWithDate()
{
    TestData::ExifSpec spec;
    spec.original = "2024:03:04 10:00:00";
    return TestData::buildJpegHeader(TestData::buildTiff(spec), 300, 200);
}

void TestTransfer::importCopiesFileAndStampsCaptureDate()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    const QString library = QDir(root).filePath("lib");
    QDir().mkpath(library);
    const QString source = QDir(root).filePath("src.jpg");
    writeFile(source, jpegWithDate());

    const auto imported = PhotoTransfer::importFile(library, source);
    QVERIFY(imported.has_value());
    QVERIFY(QFileInfo(*imported).isFile());
    QVERIFY(QFileInfo(source).isFile());
    QFile srcFile(source);
    QFile dstFile(*imported);
    QVERIFY(srcFile.open(QIODevice::ReadOnly));
    QVERIFY(dstFile.open(QIODevice::ReadOnly));
    QCOMPARE(dstFile.readAll(), srcFile.readAll());

    const qint64 expected = QDateTime(QDate(2024, 3, 4), QTime(10, 0)).toMSecsSinceEpoch();
    const qint64 actual = QFileInfo(*imported).lastModified().toMSecsSinceEpoch();
    QVERIFY(qAbs(actual - expected) < 2000);
}

void TestTransfer::importUsesSubFolderAndUniqueName()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    const QString library = QDir(root).filePath("lib");
    const QString source = QDir(root).filePath("src.jpg");
    writeFile(source, jpegWithDate());

    const auto first = PhotoTransfer::importFile(library, source, "Trip");
    QVERIFY(first.has_value());
    QCOMPARE(QFileInfo(*first).absoluteFilePath(), QDir(library).filePath("Trip/src.jpg"));
    const auto second = PhotoTransfer::importFile(library, source, "Trip");
    QVERIFY(second.has_value());
    QCOMPARE(QFileInfo(*second).absoluteFilePath(), QDir(library).filePath("Trip/src_1.jpg"));
    // Bad folder names are rejected.
    QVERIFY(!PhotoTransfer::importFile(library, source, "../escape").has_value());
    QVERIFY(!PhotoTransfer::importFile(library, source, "a\\b").has_value());
    QVERIFY(!PhotoTransfer::importFile(library, source, "/abs").has_value());
    QVERIFY(!PhotoTransfer::importFile(library, source, "a/../b").has_value());
}

void TestTransfer::importFallsBackToSourceModifiedTime()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    const QString library = QDir(root).filePath("lib");
    const QString plain = QDir(root).filePath("plain.png");
    writeFile(plain, QByteArray("\1\2\3", 3));
    QFile plainFile(plain);
    QVERIFY(plainFile.open(QIODevice::ReadOnly));
    const qint64 modified = QDateTime(QDate(2020, 9, 13), QTime(12, 26, 40)).toMSecsSinceEpoch();
    QVERIFY(plainFile.setFileTime(QDateTime::fromMSecsSinceEpoch(modified), QFileDevice::FileModificationTime));
    plainFile.close();

    const auto imported = PhotoTransfer::importFile(library, plain);
    QVERIFY(imported.has_value());
    QCOMPARE(QFileInfo(*imported).lastModified().toMSecsSinceEpoch(), modified);
    QVERIFY(!PhotoTransfer::importFile(library, QDir(root).filePath("missing.jpg")).has_value());
}

void TestTransfer::importStampsHeicAndVideoDates()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    const QString library = QDir(root).filePath("lib");
    QDir().mkpath(library);

    const QString heic = QDir(root).filePath("photo.heic");
    writeFile(heic, TestData::heicWithExifDate("2019:07:04 12:34:56"));
    const auto importedHeic = PhotoTransfer::importFile(library, heic);
    QVERIFY(importedHeic.has_value());
    const qint64 heicExpected = QDateTime(QDate(2019, 7, 4), QTime(12, 34, 56)).toMSecsSinceEpoch();
    QVERIFY(qAbs(QFileInfo(*importedHeic).lastModified().toMSecsSinceEpoch() - heicExpected) < 2000);

    constexpr qint64 videoUnix = 1700000000LL;
    const QString video = QDir(root).filePath("clip.mp4");
    writeFile(video, TestData::mp4WithMvhd(quint64(videoUnix) + TestData::Mp4EpochOffset));
    const auto importedVideo = PhotoTransfer::importFile(library, video);
    QVERIFY(importedVideo.has_value());
    QVERIFY(qAbs(QFileInfo(*importedVideo).lastModified().toMSecsSinceEpoch() - videoUnix * 1000) < 2000);
}

void TestTransfer::exportNeverOverwritesExistingFile()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    const QString source = QDir(root).filePath("src.jpg");
    writeFile(source, jpegWithDate());
    const QString downloads = QDir(root).filePath("downloads");

    const auto first = PhotoTransfer::exportFile(source, downloads);
    QVERIFY(first.has_value());
    QCOMPARE(QFileInfo(*first).absoluteFilePath(), QDir(downloads).filePath("src.jpg"));
    writeFile(QDir(downloads).filePath("src.jpg"), "existing");
    const auto second = PhotoTransfer::exportFile(source, downloads);
    QVERIFY(second.has_value());
    QCOMPARE(QFileInfo(*second).absoluteFilePath(), QDir(downloads).filePath("src_1.jpg"));
    QFile existing(QDir(downloads).filePath("src.jpg"));
    QVERIFY(existing.open(QIODevice::ReadOnly));
    QCOMPARE(existing.readAll(), QByteArray("existing"));
    QVERIFY(QFileInfo(*second).isFile());
    QVERIFY(!PhotoTransfer::exportFile(QDir(root).filePath("missing.jpg"), downloads).has_value());
}

QTEST_MAIN(TestTransfer)
#include "tst_transfer.moc"
