#include "libraryops.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

class TestLibraryOps : public QObject {
    Q_OBJECT

private slots:
    void trashNameAddsCounterOnClash();
    void trashMovesFileToTrashFolder();
    void trashMissingFileReturnsNull();
    void restoreReturnsFileAndHandlesClash();
    void emptyTrashDeletesFilesAndReturnsOriginals();
};

static void writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(data);
}

void TestLibraryOps::trashNameAddsCounterOnClash()
{
    QCOMPARE(LibraryOps::uniqueTrashName("a.jpg", 1000, [](const QString &) { return false; }),
             QStringLiteral("1000_a.jpg"));
    QStringList taken = {"1000_a.jpg", "1000_1_a.jpg"};
    QCOMPARE(LibraryOps::uniqueTrashName("a.jpg", 1000, [&](const QString &name) { return taken.contains(name); }),
             QStringLiteral("1000_2_a.jpg"));
}

void TestLibraryOps::trashMovesFileToTrashFolder()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    const QString photo = QDir(root).filePath("Vacation/a.jpg");
    writeFile(photo, "first");

    const auto entry = LibraryOps::trashPhoto(root, photo, 1000);
    QVERIFY(entry.has_value());
    QVERIFY(!QFileInfo::exists(photo));
    QCOMPARE(entry->trashedPath, QDir(root).filePath(".trash/1000_a.jpg"));
    QCOMPARE(entry->originalPath, QFileInfo(photo).absoluteFilePath());
    QCOMPARE(entry->deletedAt, 1000);
    QFile trashed(entry->trashedPath);
    QVERIFY(trashed.open(QIODevice::ReadOnly));
    QCOMPARE(trashed.readAll(), QByteArray("first"));

    // Same name and time: gets a counter.
    writeFile(photo, "second");
    const auto second = LibraryOps::trashPhoto(root, photo, 1000);
    QVERIFY(second.has_value());
    QCOMPARE(second->trashedPath, QDir(root).filePath(".trash/1000_1_a.jpg"));
    QFile again(second->trashedPath);
    QVERIFY(again.open(QIODevice::ReadOnly));
    QCOMPARE(again.readAll(), QByteArray("second"));
}

void TestLibraryOps::trashMissingFileReturnsNull()
{
    QTemporaryDir temp;
    QVERIFY(!LibraryOps::trashPhoto(temp.path(), QDir(temp.path()).filePath("gone.jpg"), 1).has_value());
}

void TestLibraryOps::restoreReturnsFileAndHandlesClash()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    const QString photo = QDir(root).filePath("Album/a.jpg");
    writeFile(photo, "original");
    const auto entry = LibraryOps::trashPhoto(root, photo, 1000);
    QVERIFY(entry.has_value());

    // Restore to the original path.
    const auto restored = LibraryOps::restoreTrashItem(*entry);
    QVERIFY(restored.has_value());
    QCOMPARE(*restored, QFileInfo(photo).absoluteFilePath());
    QFile f(photo);
    QVERIFY(f.open(QIODevice::ReadOnly));
    QCOMPARE(f.readAll(), QByteArray("original"));
    QVERIFY(!QFileInfo::exists(entry->trashedPath));

    // A new file takes the old name; restore gets a unique name.
    writeFile(photo, "new");
    writeFile(entry->trashedPath, "old");
    const auto clash = LibraryOps::restoreTrashItem(*entry);
    QVERIFY(clash.has_value());
    QCOMPARE(*clash, QDir(root).filePath("Album/a_1.jpg"));
    QFile clashFile(*clash);
    QVERIFY(clashFile.open(QIODevice::ReadOnly));
    QCOMPARE(clashFile.readAll(), QByteArray("old"));

    // Missing trashed file returns nothing.
    QVERIFY(!LibraryOps::restoreTrashItem(TrashEntry{QDir(root).filePath(".trash/gone.jpg"), photo, 1}).has_value());
}

void TestLibraryOps::emptyTrashDeletesFilesAndReturnsOriginals()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    const QString photo = QDir(root).filePath("a.jpg");
    writeFile(photo, "x");
    const auto entry = LibraryOps::trashPhoto(root, photo, 1000);
    QVERIFY(entry.has_value());
    const TrashEntry missing{QDir(root).filePath(".trash/none.jpg"), QDir(root).filePath("none.jpg"), 1};

    const QStringList originals = LibraryOps::removeTrashFiles({*entry, missing});
    QCOMPARE(originals, QStringList({entry->originalPath, missing.originalPath}));
    QVERIFY(!QFileInfo::exists(entry->trashedPath));
}

QTEST_MAIN(TestLibraryOps)
#include "tst_libraryops.moc"
