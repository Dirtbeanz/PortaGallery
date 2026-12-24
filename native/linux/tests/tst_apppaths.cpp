#include "apppaths.h"

#include <QDir>
#include <QTemporaryDir>
#include <QtTest>

class TestAppPaths : public QObject {
    Q_OBJECT

private slots:
    void usesXdgDataHome();
    void constantsMatchSharedSpec();
};

void TestAppPaths::usesXdgDataHome()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QByteArray oldXdg = qgetenv("XDG_DATA_HOME");
    qputenv("XDG_DATA_HOME", temp.path().toUtf8());

    const QString expected = QDir(temp.path()).filePath("com.photoalbum.photo_gallery");
    QCOMPARE(AppPaths::dataDir(), expected);
    QCOMPARE(AppPaths::configFile(), QDir(expected).filePath("config.json"));
    QCOMPARE(AppPaths::databaseFile(), QDir(expected).filePath("photo_gallery.db"));
    QCOMPARE(AppPaths::thumbnailsDir(), QDir(expected).filePath("thumbnails"));
    QCOMPARE(AppPaths::nativeCacheFile(), QDir(expected).filePath("native_cache.db"));

    if (oldXdg.isEmpty()) {
        qunsetenv("XDG_DATA_HOME");
    } else {
        qputenv("XDG_DATA_HOME", oldXdg);
    }
}

void TestAppPaths::constantsMatchSharedSpec()
{
    QCOMPARE(QString::fromLatin1(AppPaths::DataDirName), QStringLiteral("com.photoalbum.photo_gallery"));
    QCOMPARE(QString::fromLatin1(AppPaths::ConfigFile), QStringLiteral("config.json"));
    QCOMPARE(QString::fromLatin1(AppPaths::DatabaseFile), QStringLiteral("photo_gallery.db"));
    QCOMPARE(QString::fromLatin1(AppPaths::ThumbnailsDir), QStringLiteral("thumbnails"));
    QCOMPARE(QString::fromLatin1(AppPaths::NativeCacheFile), QStringLiteral("native_cache.db"));
    QCOMPARE(AppPaths::SchemaVersion, 9);
}

QTEST_MAIN(TestAppPaths)
#include "tst_apppaths.moc"
