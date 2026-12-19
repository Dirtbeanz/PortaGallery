#include "scanner.h"
#include "testdata.h"
#include "thumbnails.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

class TestThumbnails : public QObject {
    Q_OBJECT

private slots:
    void keyUsesFnv1aOverUtf16();
    void buildsAndReusesThumbnail();
    void usesEmbeddedThumbnailFastPath();
    void rebuildsWrongAspectRatio();
};

static PhotoItem itemFor(const QString &path)
{
    const QFileInfo fi(path);
    PhotoItem item;
    item.path = fi.absoluteFilePath();
    item.name = fi.fileName();
    item.sizeBytes = fi.size();
    item.modifiedAtMs = fi.lastModified().toMSecsSinceEpoch();
    return item;
}

static QString writeBytes(const QString &dir, const QString &name, const QByteArray &bytes)
{
    const QString path = QDir(dir).filePath(name);
    QFile f(path);
    if (f.open(QIODevice::WriteOnly))
        f.write(bytes);
    return path;
}

void TestThumbnails::keyUsesFnv1aOverUtf16()
{
    // FNV-1a 32-bit over UTF-16 code units of "/a.jpg|100|2000".
    QCOMPARE(ThumbnailKey::key("/a.jpg", 100, 2000), QString::fromLatin1("6a0772ff"));
    QCOMPARE(ThumbnailKey::key("/b.jpg", 0, 0).contains(QRegularExpression("^[0-9a-f]+$")), true);
    QVERIFY(ThumbnailKey::key("/x.jpg", 1, 1).size() <= 8);
}

void TestThumbnails::buildsAndReusesThumbnail()
{
    QTemporaryDir temp;
    const QString source = writeBytes(temp.path(), "big.jpg",
        TestData::encodeJpeg([] {
            QImage img(1000, 500, QImage::Format_RGB32);
            img.fill(QColor(200, 100, 50));
            return img;
        }()));
    const QString cacheDir = QDir(temp.path()).filePath("thumbs");
    ThumbnailCache cache(cacheDir);
    const PhotoItem item = itemFor(source);
    const QString thumb = cache.get(item);
    QVERIFY(QFileInfo::exists(thumb));
    QVERIFY(thumb.startsWith(cacheDir));
    QCOMPARE(QFileInfo(thumb).fileName(), ThumbnailKey::key(item.path, item.sizeBytes, item.modifiedAtMs) + ".jpg");
    QImage image(thumb);
    QVERIFY(!image.isNull());
    QCOMPARE(image.width(), 320);
    QCOMPARE(image.height(), 160);

    const QDateTime before = QFileInfo(thumb).lastModified();
    QCOMPARE(cache.get(item), thumb);
    QCOMPARE(QFileInfo(thumb).lastModified(), before);
}

void TestThumbnails::usesEmbeddedThumbnailFastPath()
{
    QTemporaryDir temp;
    TestData::ExifSpec spec;
    spec.embeddedThumbnail = TestData::solidJpeg(200, 120);
    const QString source = writeBytes(temp.path(), "withthumb.jpg",
        TestData::buildJpegHeader(TestData::buildTiff(spec), 1200, 720));
    ThumbnailCache cache(QDir(temp.path()).filePath("thumbs"));
    const QString thumb = cache.get(itemFor(source));
    QVERIFY(QFileInfo::exists(thumb));
    QFile f(thumb);
    QVERIFY(f.open(QIODevice::ReadOnly));
    QCOMPARE(f.readAll(), spec.embeddedThumbnail);
}

void TestThumbnails::rebuildsWrongAspectRatio()
{
    QTemporaryDir temp;
    const QString source = writeBytes(temp.path(), "wide.jpg", TestData::solidJpeg(1000, 500));
    ThumbnailCache cache(QDir(temp.path()).filePath("thumbs"));
    const PhotoItem item = itemFor(source);
    const QString target = cache.targetFor(item);
    QDir().mkpath(QFileInfo(target).absolutePath());
    QFile bad(target);
    QVERIFY(bad.open(QIODevice::WriteOnly));
    bad.write(TestData::solidJpeg(200, 200));
    bad.close();

    // Trusted ratio is 2.0, cached thumb is 1.0: rebuild.
    const QString thumb = cache.get(item, 2.0);
    QCOMPARE(thumb, target);
    const QImage image(target);
    QCOMPARE(image.width(), 320);
    QCOMPARE(image.height(), 160);
}

QTEST_MAIN(TestThumbnails)
#include "tst_thumbnails.moc"
