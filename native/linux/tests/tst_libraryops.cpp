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
    void renameAlbumRejectsBadNamesAndMovesFolder();
    void dissolveAlbumMovesFilesToRootAndKeepsNested();
    void movePhotosCreatesAlbumAndAvoidsSelfClash();
    void trashAlbumTrashesPhotosAndRemovesFolder();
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

void TestLibraryOps::renameAlbumRejectsBadNamesAndMovesFolder()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    writeFile(QDir(root).filePath("2024/a.jpg"), "a");
    QDir().mkpath(QDir(root).filePath("Other"));

    QVERIFY(!LibraryOps::renameAlbum(root, "", "New"));
    QVERIFY(!LibraryOps::renameAlbum(root, "2024", " "));
    QVERIFY(!LibraryOps::renameAlbum(root, "2024", "a/b"));
    QVERIFY(!LibraryOps::renameAlbum(root, "2024", "Other"));
    QVERIFY(!LibraryOps::renameAlbum(root, "Missing", "New"));
    QVERIFY(!LibraryOps::renameAlbum(root, "2024", ".."));

    QVERIFY(LibraryOps::renameAlbum(root, "2024", " Trip "));
    QVERIFY(!QFileInfo::exists(QDir(root).filePath("2024")));
    QVERIFY(QFileInfo::exists(QDir(root).filePath("Trip/a.jpg")));
}

void TestLibraryOps::dissolveAlbumMovesFilesToRootAndKeepsNested()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    writeFile(QDir(root).filePath("a.jpg"), "root");
    writeFile(QDir(root).filePath("2024/a.jpg"), "dup");
    writeFile(QDir(root).filePath("2024/b.jpg"), "b");

    const auto moves = LibraryOps::dissolveAlbum(root, "2024");
    QCOMPARE(moves.size(), 2);
    QCOMPARE(QFileInfo(moves[0].first).fileName(), QString("a.jpg"));
    QCOMPARE(moves[0].second, QDir(root).filePath("a_1.jpg"));
    QCOMPARE(QFileInfo(moves[1].first).fileName(), QString("b.jpg"));
    QCOMPARE(moves[1].second, QDir(root).filePath("b.jpg"));
    QVERIFY(!QFileInfo::exists(QDir(root).filePath("2024")));
    QVERIFY(LibraryOps::dissolveAlbum(root, "").isEmpty());
    QVERIFY(LibraryOps::dissolveAlbum(root, "Missing").isEmpty());

    // Nested album folders keep their files, and the folder stays.
    writeFile(QDir(root).filePath("Trip/a.jpg"), "a");
    writeFile(QDir(root).filePath("Trip/Day/b.jpg"), "b");
    QCOMPARE(LibraryOps::dissolveAlbum(root, "Trip").size(), 1);
    QVERIFY(QFileInfo::exists(QDir(root).filePath("a_2.jpg")));
    QVERIFY(QFileInfo::exists(QDir(root).filePath("Trip/Day/b.jpg")));
}

void TestLibraryOps::movePhotosCreatesAlbumAndAvoidsSelfClash()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    writeFile(QDir(root).filePath("2024/a.jpg"), "a");
    writeFile(QDir(root).filePath("2024/b.jpg"), "b");
    writeFile(QDir(root).filePath("Trip/a.jpg"), "existing");
    QVector<PhotoItem> photos;
    for (const QString &path : {QDir(root).filePath("2024/a.jpg"), QDir(root).filePath("2024/b.jpg")}) {
        PhotoItem item;
        item.path = path;
        item.name = QFileInfo(path).fileName();
        item.album = "2024";
        photos.push_back(item);
    }
    const auto moved = LibraryOps::movePhotosToAlbum(root, photos, "Trip");
    QCOMPARE(moved.size(), 2);
    QCOMPARE(moved[0].second, QDir(root).filePath("Trip/a_1.jpg"));
    QCOMPARE(moved[1].second, QDir(root).filePath("Trip/b.jpg"));
    QVERIFY(!QFileInfo::exists(QDir(root).filePath("2024/a.jpg")));

    // Move back to root; name clash with self must not rename.
    PhotoItem back;
    back.path = QDir(root).filePath("Trip/b.jpg");
    back.name = QStringLiteral("b.jpg");
    const auto rootMoves = LibraryOps::movePhotosToAlbum(root, {back}, QString());
    QCOMPARE(rootMoves.size(), 1);
    QCOMPARE(rootMoves[0].second, QDir(root).filePath("b.jpg"));

    // New nested album is created.
    PhotoItem nested = back;
    nested.path = QDir(root).filePath("b.jpg");
    QCOMPARE(LibraryOps::movePhotosToAlbum(root, {nested}, "New/Nested").size(), 1);
    QVERIFY(QFileInfo::exists(QDir(root).filePath("New/Nested/b.jpg")));
}

void TestLibraryOps::trashAlbumTrashesPhotosAndRemovesFolder()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    writeFile(QDir(root).filePath("2024/a.jpg"), "a");
    writeFile(QDir(root).filePath("2024/Day/b.jpg"), "b");
    writeFile(QDir(root).filePath("Other/c.jpg"), "c");
    QVector<PhotoItem> photos;
    for (const auto &[path, album] : QVector<QPair<QString, QString>>{
             {QDir(root).filePath("2024/a.jpg"), "2024"},
             {QDir(root).filePath("2024/Day/b.jpg"), "2024/Day"},
             {QDir(root).filePath("Other/c.jpg"), "Other"}}) {
        PhotoItem item;
        item.path = path;
        item.name = QFileInfo(path).fileName();
        item.album = album;
        photos.push_back(item);
    }
    const auto entries = LibraryOps::trashAlbum(root, "2024", photos, 1000);
    QCOMPARE(entries.size(), 2);
    QVERIFY(!QFileInfo::exists(QDir(root).filePath("2024")));
    QVERIFY(QFileInfo::exists(QDir(root).filePath("Other/c.jpg")));
    QVERIFY(QFileInfo::exists(QDir(root).filePath(".trash/1000_a.jpg")));
    QVERIFY(QFileInfo::exists(QDir(root).filePath(".trash/1000_b.jpg")));
    QVERIFY(LibraryOps::trashAlbum(root, "", photos, 1000).isEmpty());
}

QTEST_MAIN(TestLibraryOps)
#include "tst_libraryops.moc"
