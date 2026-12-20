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
