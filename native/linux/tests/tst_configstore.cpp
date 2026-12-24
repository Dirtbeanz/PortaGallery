#include "configstore.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

class TestConfigStore : public QObject {
    Q_OBJECT

private slots:
    void missingFileGivesDefaults();
    void savesAndLoadsAndKeepsUnknownKeys();
    void savesAndLoadsThemeAndAccent();
    void loadsThemeAndAccentFromFile();
    void savesAndLoadsAlbumAndCollectionLayout();
    void layoutDefaultsToListAndIgnoresUnknownValues();
    void missingLibraryFolderIsNotConfigured();
};

void TestConfigStore::missingFileGivesDefaults()
{
    QTemporaryDir temp;
    ConfigStore store(QDir(temp.path()).filePath("config.json"));
    store.load();
    QVERIFY(!store.isConfigured);
    QVERIFY(!store.hasLibrary());
    QVERIFY(store.libraryPath.isEmpty());
    QVERIFY(!store.showHiddenFolders);
    QCOMPARE(store.theme, QStringLiteral("system"));
    QCOMPARE(store.accentColor, QStringLiteral("blue"));
    QCOMPARE(store.albumLayout, QStringLiteral("list"));
    QCOMPARE(store.collectionLayout, QStringLiteral("list"));
}

void TestConfigStore::savesAndLoadsAndKeepsUnknownKeys()
{
    QTemporaryDir temp;
    const QString path = QDir(temp.path()).filePath("config.json");
    {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(R"({"libraryPath":"/old","showHiddenFolders":false,"futureKey":42})");
    }
    ConfigStore store(path);
    store.load();
    QVERIFY(store.saveLibraryPath(temp.path()));
    QVERIFY(store.saveShowHiddenFolders(true));

    ConfigStore again(path);
    again.load();
    QVERIFY(again.isConfigured);
    QCOMPARE(again.libraryPath, temp.path());
    QVERIFY(again.showHiddenFolders);

    QFile f(path);
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QJsonObject obj = QJsonDocument::fromJson(f.readAll()).object();
    QCOMPARE(obj.value("futureKey").toInt(), 42);
    QCOMPARE(obj.value("libraryPath").toString(), temp.path());
    QVERIFY(obj.value("showHiddenFolders").toBool());
    QVERIFY(QDir(temp.path()).entryList(QDir::Files).contains("config.json"));
}

void TestConfigStore::savesAndLoadsThemeAndAccent()
{
    QTemporaryDir temp;
    const QString path = QDir(temp.path()).filePath("config.json");
    {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(R"({"futureKey":42})");
    }
    ConfigStore store(path);
    store.load();
    QVERIFY(store.saveTheme(QStringLiteral("dark")));
    QVERIFY(store.saveAccentColor(QStringLiteral("violet")));

    ConfigStore again(path);
    again.load();
    QCOMPARE(again.theme, QStringLiteral("dark"));
    QCOMPARE(again.accentColor, QStringLiteral("violet"));

    QFile f(path);
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QJsonObject obj = QJsonDocument::fromJson(f.readAll()).object();
    QCOMPARE(obj.value(QStringLiteral("theme")).toString(), QStringLiteral("dark"));
    QCOMPARE(obj.value(QStringLiteral("accentColor")).toString(), QStringLiteral("violet"));
    QCOMPARE(obj.value(QStringLiteral("futureKey")).toInt(), 42);
}

void TestConfigStore::loadsThemeAndAccentFromFile()
{
    QTemporaryDir temp;
    const QString path = QDir(temp.path()).filePath("config.json");
    {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(R"({"libraryPath":"/photos","theme":"light","accentColor":"amber"})");
    }
    ConfigStore store(path);
    store.load();
    QCOMPARE(store.theme, QStringLiteral("light"));
    QCOMPARE(store.accentColor, QStringLiteral("amber"));
}

void TestConfigStore::savesAndLoadsAlbumAndCollectionLayout()
{
    QTemporaryDir temp;
    const QString path = QDir(temp.path()).filePath("config.json");
    {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(R"({"futureKey":42})");
    }
    ConfigStore store(path);
    store.load();
    QVERIFY(store.saveAlbumLayout(QStringLiteral("grid")));
    QVERIFY(store.saveCollectionLayout(QStringLiteral("grid")));

    ConfigStore again(path);
    again.load();
    QCOMPARE(again.albumLayout, QStringLiteral("grid"));
    QCOMPARE(again.collectionLayout, QStringLiteral("grid"));

    QFile f(path);
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QJsonObject obj = QJsonDocument::fromJson(f.readAll()).object();
    QCOMPARE(obj.value(QStringLiteral("albumLayout")).toString(), QStringLiteral("grid"));
    QCOMPARE(obj.value(QStringLiteral("collectionLayout")).toString(), QStringLiteral("grid"));
    QCOMPARE(obj.value(QStringLiteral("futureKey")).toInt(), 42);

    QVERIFY(store.saveAlbumLayout(QStringLiteral("weird")));
    QCOMPARE(store.albumLayout, QStringLiteral("list"));
}

void TestConfigStore::layoutDefaultsToListAndIgnoresUnknownValues()
{
    QTemporaryDir temp;
    const QString path = QDir(temp.path()).filePath("config.json");
    {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(R"({"albumLayout":"mosaic","collectionLayout":"grid"})");
    }
    ConfigStore store(path);
    store.load();
    QCOMPARE(store.albumLayout, QStringLiteral("list"));
    QCOMPARE(store.collectionLayout, QStringLiteral("grid"));
}

void TestConfigStore::missingLibraryFolderIsNotConfigured()
{
    QTemporaryDir temp;
    ConfigStore store(QDir(temp.path()).filePath("config.json"));
    QVERIFY(store.saveLibraryPath(QDir(temp.path()).filePath("does-not-exist")));
    ConfigStore again(QDir(temp.path()).filePath("config.json"));
    again.load();
    QVERIFY(!again.isConfigured);
    QVERIFY(again.hasLibrary());
    QCOMPARE(again.libraryPath, QDir(temp.path()).filePath("does-not-exist"));
}

QTEST_MAIN(TestConfigStore)
#include "tst_configstore.moc"
