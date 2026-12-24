#include "scanner.h"
#include "testdata.h"
#include "thumbnails.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

class TestThumbnails : public QObject {
    Q_OBJECT

private slots:
    void keyUsesFnv1aOverUtf16();
    void buildsAndReusesThumbnail();
    void usesEmbeddedThumbnailFastPath();
    void rebuildsWrongAspectRatio();
    void makesVideoThumbnailAndReusesItWithoutSource();
    void trustedRatioUsesCachedThumbWithoutSource();
    void trustedRatioPolicyMatchesKnownMetadata();
    void unknownRatioKeepsCachedThumbForPng();
    void fallsBackToMagickForUnsupportedImage();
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

void TestThumbnails::makesVideoThumbnailAndReusesItWithoutSource()
{
    const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (ffmpeg.isEmpty())
        QSKIP("ffmpeg is not installed");
    QTemporaryDir temp;
    const QString clip = QDir(temp.path()).filePath(QStringLiteral("clip.mp4"));
    QProcess process;
    process.start(ffmpeg, {
        QStringLiteral("-nostdin"), QStringLiteral("-hide_banner"),
        QStringLiteral("-loglevel"), QStringLiteral("error"),
        QStringLiteral("-f"), QStringLiteral("lavfi"),
        QStringLiteral("-i"), QStringLiteral("color=c=red:s=160x90:d=2:r=10"),
        QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
        QStringLiteral("-y"), clip,
    });
    QVERIFY(process.waitForStarted(5000));
    QVERIFY(process.waitForFinished(30000));
    QVERIFY2(process.exitCode() == 0 && process.exitStatus() == QProcess::NormalExit,
             process.readAllStandardError().constData());
    QVERIFY(QFileInfo::exists(clip));

    ThumbnailCache cache(QDir(temp.path()).filePath(QStringLiteral("thumbs")));
    PhotoItem item = itemFor(clip);
    item.isVideo = true;
    item.aspectRatio = 1.0;
    const QString thumb = cache.get(item, -1.0);
    QVERIFY(!thumb.isEmpty());
    QVERIFY(QFileInfo::exists(thumb));
    const QImage image(thumb);
    QVERIFY(!image.isNull());
    QCOMPARE(image.width(), 160);
    QCOMPARE(image.height(), 90);
    const QColor center = image.pixelColor(image.width() / 2, image.height() / 2);
    QVERIFY2(center.red() > 150, qPrintable(center.name()));
    QVERIFY2(center.green() < 100, qPrintable(center.name()));
    QVERIFY2(center.blue() < 100, qPrintable(center.name()));

    // Cached video thumbnails stay valid after the source is gone.
    QVERIFY(QFile::remove(clip));
    QCOMPARE(cache.get(item, -1.0), thumb);
    const QImage again(thumb);
    QVERIFY(!again.isNull());
}

void TestThumbnails::trustedRatioUsesCachedThumbWithoutSource()
{
    QTemporaryDir temp;
    const QString source = writeBytes(temp.path(), QStringLiteral("wide.jpg"),
                                      TestData::solidJpeg(1000, 500));
    ThumbnailCache cache(QDir(temp.path()).filePath(QStringLiteral("thumbs")));
    const PhotoItem item = itemFor(source);
    const QString thumb = cache.get(item, 2.0);
    QVERIFY(QFileInfo::exists(thumb));
    QVERIFY(QFile::remove(source));
    QCOMPARE(cache.get(item, 2.0), thumb);
    const QImage image(thumb);
    QCOMPARE(image.width(), 320);
    QCOMPARE(image.height(), 160);
}

void TestThumbnails::trustedRatioPolicyMatchesKnownMetadata()
{
    PhotoItem item;
    item.path = QStringLiteral("/fixture/pic.jpg");
    item.aspectRatio = 1.5;
    item.aspectRatioKnown = false;
    QCOMPARE(trustedRatioFor(item), -1.0);
    item.aspectRatioKnown = true;
    QCOMPARE(trustedRatioFor(item), 1.5);
    item.aspectRatio = 1.0;
    QCOMPARE(trustedRatioFor(item), 1.0);
    item.isVideo = true;
    QCOMPARE(trustedRatioFor(item), -1.0);
    item.isVideo = false;
    item.aspectRatio = 1.0 / 0.0;
    QCOMPARE(trustedRatioFor(item), -1.0);
    item.aspectRatio = 0.0;
    QCOMPARE(trustedRatioFor(item), -1.0);
}

void TestThumbnails::unknownRatioKeepsCachedThumbForPng()
{
    QTemporaryDir temp;
    // Exif metadata does not size PNG files, so the ratio is unknown.
    const QString source = QDir(temp.path()).filePath(QStringLiteral("wide.png"));
    QImage img(400, 200, QImage::Format_RGB32);
    img.fill(QColor(40, 120, 200));
    QVERIFY(img.save(source, "PNG"));
    PhotoItem item = itemFor(source);
    item.aspectRatio = 1.0;
    item.aspectRatioKnown = false;
    QCOMPARE(trustedRatioFor(item), -1.0);

    ThumbnailCache cache(QDir(temp.path()).filePath(QStringLiteral("thumbs")));
    const QString thumb = cache.get(item, trustedRatioFor(item));
    QVERIFY(QFileInfo::exists(thumb));
    const QImage image(thumb);
    QCOMPARE(image.width(), 320);
    QCOMPARE(image.height(), 160);
    const QDateTime before = QFileInfo(thumb).lastModified();
    QCOMPARE(cache.get(item, trustedRatioFor(item)), thumb);
    QCOMPARE(QFileInfo(thumb).lastModified(), before);
}

void TestThumbnails::fallsBackToMagickForUnsupportedImage()
{
    const QString magick = QStandardPaths::findExecutable(QStringLiteral("magick"));
    const QString convert = QStandardPaths::findExecutable(QStringLiteral("convert"));
    if (magick.isEmpty() && convert.isEmpty())
        QSKIP("ImageMagick is not installed");
    QTemporaryDir temp;
    // MIFF is ImageMagick's own format, so Qt cannot read it directly.
    const QString source = QDir(temp.path()).filePath(QStringLiteral("solid.miff"));
    QProcess make;
    make.start(magick.isEmpty() ? convert : magick,
               {QStringLiteral("-size"), QStringLiteral("400x200"),
                QStringLiteral("xc:#3366cc"), source});
    QVERIFY(make.waitForStarted(5000));
    QVERIFY(make.waitForFinished(20000));
    QVERIFY2(make.exitCode() == 0 && make.exitStatus() == QProcess::NormalExit,
             make.readAllStandardError().constData());
    if (QImageReader(source).canRead())
        QSKIP("Qt already decodes MIFF; the ImageMagick fallback is not used");
    ThumbnailCache cache(QDir(temp.path()).filePath(QStringLiteral("thumbs")));
    const QString thumb = cache.get(itemFor(source));
    QVERIFY2(!thumb.isEmpty(), "ImageMagick fallback returned no thumbnail");
    const QImage image(thumb);
    QVERIFY(!image.isNull());
    QCOMPARE(image.width(), 320);
    QCOMPARE(image.height(), 160);
    const QColor center = image.pixelColor(image.width() / 2, image.height() / 2);
    QVERIFY2(center.blue() > 120, qPrintable(center.name()));
}

QTEST_MAIN(TestThumbnails)
#include "tst_thumbnails.moc"
