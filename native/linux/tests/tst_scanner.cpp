#include "mediatypes.h"
#include "scanner.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

class TestScanner : public QObject {
    Q_OBJECT

private slots:
    void mediaTypesMatchSpec();
    void scansAndGroupsAlbums();
    void hiddenAndNomediaRules();
    void skipsSymlinks();
};

static void touch(const QString &path)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("x");
}

void TestScanner::mediaTypesMatchSpec()
{
    QVERIFY(MediaTypes::isSupported("x.jpg"));
    QVERIFY(MediaTypes::isSupported("x.HEIC"));
    QVERIFY(MediaTypes::isSupported("x.cr3"));
    QVERIFY(MediaTypes::isSupported("x.mp4"));
    QVERIFY(!MediaTypes::isSupported("x.pdf"));
    QVERIFY(!MediaTypes::isSupported("noext"));
    QVERIFY(MediaTypes::isVideoPath("x.MOV"));
    QVERIFY(!MediaTypes::isVideoPath("x.jpg"));
    QVERIFY(MediaTypes::isRawPath("x.dng"));
}

void TestScanner::scansAndGroupsAlbums()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    touch(QDir(root).filePath("a.jpg"));
    touch(QDir(root).filePath("b.png"));
    touch(QDir(root).filePath("ignore.txt"));
    touch(QDir(root).filePath("Vacation/beach.jpg"));
    touch(QDir(root).filePath("Vacation/Day/clip.mp4"));

    const auto photos = Scanner(false).scan(root);
    QCOMPARE(photos.size(), 4);
    QStringList names, albums;
    for (const PhotoItem &p : photos) {
        names << p.name;
        albums << p.album;
        QVERIFY(p.path.startsWith(root));
    }
    QVERIFY(names.contains("beach.jpg"));
    QVERIFY(!names.contains("ignore.txt"));
    QVERIFY(albums.contains("Vacation"));
    QVERIFY(albums.contains("Vacation/Day"));
    QVERIFY(albums.contains(""));
    for (const PhotoItem &p : photos)
        if (p.name == "clip.mp4")
            QVERIFY(p.isVideo);
}

void TestScanner::hiddenAndNomediaRules()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    touch(QDir(root).filePath("a.jpg"));
    touch(QDir(root).filePath(".hidden.jpg"));
    touch(QDir(root).filePath(".hiddenDir/secret.jpg"));
    touch(QDir(root).filePath(".trash/old.jpg"));
    touch(QDir(root).filePath("Private/.nomedia"));
    touch(QDir(root).filePath("Private/pic.jpg"));

    const auto normal = Scanner(false).scan(root);
    QCOMPARE(normal.size(), 1);
    QCOMPARE(normal[0].name, QString("a.jpg"));

    const auto shown = Scanner(true).scan(root);
    QStringList names;
    for (const PhotoItem &p : shown)
        names << p.name;
    QVERIFY(names.contains("a.jpg"));
    QVERIFY(names.contains(".hidden.jpg"));
    QVERIFY(names.contains("secret.jpg"));
    QVERIFY(names.contains("pic.jpg"));
    QVERIFY(!names.contains("old.jpg"));
}

void TestScanner::skipsSymlinks()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    touch(QDir(root).filePath("a.jpg"));
    const QString outside = QDir(root).filePath("outside");
    touch(QDir(outside).filePath("real.jpg"));
    QVERIFY(QFile::link(QDir(outside).filePath("real.jpg"), QDir(root).filePath("link.jpg")));
    QVERIFY(QDir(outside).exists());

    const auto photos = Scanner(false).scan(root);
    QStringList names;
    for (const PhotoItem &p : photos)
        names << p.name;
    QVERIFY(names.contains("a.jpg"));
    QVERIFY(!names.contains("link.jpg"));
}

QTEST_MAIN(TestScanner)
#include "tst_scanner.moc"
