#include "nativecache.h"

#include <QDir>
#include <QTemporaryDir>
#include <QtTest>

class TestNativeCache : public QObject {
    Q_OBJECT

private slots:
    void storesAndLoadsRowsByKind();
    void replacesRowsAndKeepsOtherKinds();
    void handlesClosedAndInvalidPaths();
    void persistsAcrossReopen();
};

static NativeCacheEntry entry(qint64 size, qint64 modified, const QString &value)
{
    NativeCacheEntry e;
    e.sizeBytes = size;
    e.modifiedAt = modified;
    e.value = value;
    return e;
}

void TestNativeCache::storesAndLoadsRowsByKind()
{
    QTemporaryDir temp;
    NativeCache cache;
    QVERIFY(cache.isOpen() == false);
    QVERIFY(cache.load(QStringLiteral("gps")).isEmpty());
    QVERIFY(!cache.put(QStringLiteral("gps"), QStringLiteral("/a.jpg"), entry(1, 2, QStringLiteral("1,2"))));
    QVERIFY(cache.open(QDir(temp.path()).filePath(QStringLiteral("native_cache.db"))));
    QVERIFY(cache.isOpen());
    QVERIFY(cache.put(QStringLiteral("gps"), QStringLiteral("/a.jpg"), entry(100, 2000, QStringLiteral("48.8,2.3"))));
    QVERIFY(cache.putMany(QStringLiteral("gps"),
                          {{QStringLiteral("/b.jpg"), entry(300, 4000, QString())},
                           {QStringLiteral("/c.jpg"), entry(500, 6000, QStringLiteral("-33.8,151.2"))}}));
    QVERIFY(cache.put(QStringLiteral("signature"), QStringLiteral("/a.jpg"), entry(100, 2000, QStringLiteral("1000_abc_def"))));

    const QHash<QString, NativeCacheEntry> gps = cache.load(QStringLiteral("gps"));
    QCOMPARE(gps.size(), 3);
    QCOMPARE(gps.value(QStringLiteral("/a.jpg")).sizeBytes, 100);
    QCOMPARE(gps.value(QStringLiteral("/a.jpg")).modifiedAt, 2000);
    QCOMPARE(gps.value(QStringLiteral("/a.jpg")).value, QStringLiteral("48.8,2.3"));
    QVERIFY(gps.contains(QStringLiteral("/b.jpg")));
    QVERIFY(gps.value(QStringLiteral("/b.jpg")).value.isEmpty());
    QCOMPARE(gps.value(QStringLiteral("/c.jpg")).value, QStringLiteral("-33.8,151.2"));

    const QHash<QString, NativeCacheEntry> sigs = cache.load(QStringLiteral("signature"));
    QCOMPARE(sigs.size(), 1);
    QCOMPARE(sigs.value(QStringLiteral("/a.jpg")).value, QStringLiteral("1000_abc_def"));
    QVERIFY(cache.load(QStringLiteral("missing")).isEmpty());
}

void TestNativeCache::replacesRowsAndKeepsOtherKinds()
{
    QTemporaryDir temp;
    NativeCache cache;
    QVERIFY(cache.open(QDir(temp.path()).filePath(QStringLiteral("native_cache.db"))));
    QVERIFY(cache.put(QStringLiteral("gps"), QStringLiteral("/a.jpg"), entry(1, 10, QStringLiteral("1,2"))));
    QVERIFY(cache.put(QStringLiteral("gps"), QStringLiteral("/a.jpg"), entry(2, 20, QStringLiteral("3,4"))));
    QVERIFY(cache.put(QStringLiteral("signature"), QStringLiteral("/a.jpg"), entry(2, 20, QStringLiteral("sig"))));
    const QHash<QString, NativeCacheEntry> gps = cache.load(QStringLiteral("gps"));
    QCOMPARE(gps.size(), 1);
    QCOMPARE(gps.value(QStringLiteral("/a.jpg")).sizeBytes, 2);
    QCOMPARE(gps.value(QStringLiteral("/a.jpg")).modifiedAt, 20);
    QCOMPARE(gps.value(QStringLiteral("/a.jpg")).value, QStringLiteral("3,4"));
    QCOMPARE(cache.load(QStringLiteral("signature")).value(QStringLiteral("/a.jpg")).value,
             QStringLiteral("sig"));
    QVERIFY(cache.putMany(QStringLiteral("gps"), {}));
    QCOMPARE(cache.load(QStringLiteral("gps")).size(), 1);
}

void TestNativeCache::handlesClosedAndInvalidPaths()
{
    QTemporaryDir temp;
    // The parent path is a file, so the cache folder cannot be created.
    const QString blocker = QDir(temp.path()).filePath(QStringLiteral("blocker"));
    {
        QFile f(blocker);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("x");
    }
    NativeCache cache;
    QVERIFY(!cache.open(QDir(blocker).filePath(QStringLiteral("native_cache.db"))));
    QVERIFY(!cache.isOpen());
    QVERIFY(!cache.lastError().isEmpty());

    QVERIFY(cache.open(QDir(temp.path()).filePath(QStringLiteral("ok.db"))));
    QVERIFY(cache.isOpen());
    cache.close();
    QVERIFY(!cache.isOpen());
    QVERIFY(cache.load(QStringLiteral("gps")).isEmpty());
    QVERIFY(!cache.put(QStringLiteral("gps"), QStringLiteral("/a.jpg"), entry(1, 2, QStringLiteral("1,2"))));
    cache.close();
}

void TestNativeCache::persistsAcrossReopen()
{
    QTemporaryDir temp;
    const QString path = QDir(temp.path()).filePath(QStringLiteral("native_cache.db"));
    {
        NativeCache cache;
        QVERIFY(cache.open(path));
        QVERIFY(cache.put(QStringLiteral("gps"), QStringLiteral("/a.jpg"),
                          entry(11, 22, QStringLiteral("48.8566,2.3522"))));
        QVERIFY(cache.put(QStringLiteral("signature"), QStringLiteral("/b.jpg"),
                          entry(33, 44, QStringLiteral("123_aa_bb"))));
    }
    QVERIFY(QFileInfo::exists(path));
    NativeCache reopened;
    QVERIFY(reopened.open(path));
    const QHash<QString, NativeCacheEntry> gps = reopened.load(QStringLiteral("gps"));
    QCOMPARE(gps.size(), 1);
    QCOMPARE(gps.value(QStringLiteral("/a.jpg")).value, QStringLiteral("48.8566,2.3522"));
    const QHash<QString, NativeCacheEntry> sigs = reopened.load(QStringLiteral("signature"));
    QCOMPARE(sigs.value(QStringLiteral("/b.jpg")).value, QStringLiteral("123_aa_bb"));
}

QTEST_MAIN(TestNativeCache)
#include "tst_nativecache.moc"
