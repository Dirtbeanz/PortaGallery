#include "report.h"

#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTime>
#include <QTimeZone>
#include <QtTest>

class TestReport : public QObject {
    Q_OBJECT

private slots:
    void csvHasFlutterColumnsEscapingAndIsoDates();
    void summaryCountsPhotosVideosBytesAndAlbums();
    void writeCreatesFoldersAndFile();
};

static PhotoItem photo(const QString &name, const QString &album, qint64 size, bool video = false)
{
    PhotoItem item;
    item.path = QStringLiteral("/lib/%1/%2").arg(album, name);
    item.name = name;
    item.album = album;
    item.sizeBytes = size;
    item.modifiedAtMs = QDateTime(QDate(2024, 3, 4), QTime(10, 0), QTimeZone("UTC")).toMSecsSinceEpoch();
    item.isVideo = video;
    return item;
}

void TestReport::csvHasFlutterColumnsEscapingAndIsoDates()
{
    PhotoItem clip;
    clip.path = QStringLiteral("/lib/clip.mp4");
    clip.name = QStringLiteral("clip.mp4");
    clip.album = QString();
    clip.sizeBytes = 2048;
    clip.modifiedAtMs = 0;
    clip.isVideo = true;
    const QVector<PhotoItem> photos = {photo(QStringLiteral("a \"quoted\".jpg"), QStringLiteral("Trip"), 1024), clip};
    const QStringList lines = BackupReport::csv(photos, 0).split(QLatin1Char('\n'));
    QCOMPARE(lines.size(), 3);
    QCOMPARE(lines[0], QStringLiteral("path,name,album,type,size_bytes,date_modified"));
    QCOMPARE(lines[1], QStringLiteral("\"/lib/Trip/a \"\"quoted\"\".jpg\",\"a \"\"quoted\"\".jpg\",\"Trip\",photo,1024,2024-03-04T10:00:00"));
    QCOMPARE(lines[2], QStringLiteral("\"/lib/clip.mp4\",\"clip.mp4\",\"Photos\",video,2048,1970-01-01T00:00:00"));
}

void TestReport::summaryCountsPhotosVideosBytesAndAlbums()
{
    const BackupReport::Summary s = BackupReport::summary({
        photo("a.jpg", "Trip", 100),
        photo("b.jpg", "Trip", 200),
        photo("c.jpg", "", 300),
        photo("v.mp4", "", 400, true),
    });
    QCOMPARE(s.total, 4);
    QCOMPARE(s.photos, 3);
    QCOMPARE(s.videos, 1);
    QCOMPARE(s.totalBytes, qint64(1000));
    QCOMPARE(s.albums.size(), 2);
    QCOMPARE(s.albums[0].first, QString("Photos"));
    QCOMPARE(s.albums[0].second, 2);
    QCOMPARE(s.albums[1].first, QString("Trip"));
    QCOMPARE(s.albums[1].second, 2);
}

void TestReport::writeCreatesFoldersAndFile()
{
    QTemporaryDir temp;
    const QString target = QDir(temp.path()).filePath("out/portagallery_report.csv");
    const auto written = BackupReport::write({photo("a.jpg", "", 5)}, target, 0);
    QVERIFY(written.has_value());
    QVERIFY(QFileInfo(*written).isFile());
    QFile file(target);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY(file.readAll().startsWith(BackupReport::kHeader));
}

QTEST_MAIN(TestReport)
#include "tst_report.moc"
