#include "database.h"

#include <QDir>
#include <QTemporaryDir>
#include <QtTest>
#include <sqlite3.h>

class TestDatabase : public QObject {
    Q_OBJECT

private slots:
    void createsSchemaVersion9();
    void roundTripsAllData();
    void removesNotes();
    void trimsSpacedTagsOnRead();
    void migratesPathMetadata();
    void clearsTrash();
    void rejectsNewerVersion();
    void migratesOldVersion();
};

static int queryInt(const QString &path, const char *sql)
{
    sqlite3 *db = nullptr;
    int value = -1;
    if (sqlite3_open(path.toUtf8().constData(), &db) == SQLITE_OK) {
        sqlite3_stmt *stmt = nullptr;
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) == SQLITE_OK) {
            if (sqlite3_step(stmt) == SQLITE_ROW)
                value = sqlite3_column_int(stmt, 0);
            sqlite3_finalize(stmt);
        }
        sqlite3_close(db);
    }
    return value;
}

void TestDatabase::createsSchemaVersion9()
{
    QTemporaryDir temp;
    const QString path = QDir(temp.path()).filePath("photo_gallery.db");
    Database db;
    QVERIFY2(db.open(path), qPrintable(db.lastError()));
    QCOMPARE(queryInt(path, "PRAGMA user_version"), 9);
    QCOMPARE(queryInt(path, "SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name IN "
                             "('favorites','notes','virtual_albums','virtual_album_items',"
                             "'photo_cache','date_overrides','trash','rotation_overrides')"), 8);
}

void TestDatabase::roundTripsAllData()
{
    QTemporaryDir temp;
    const QString path = QDir(temp.path()).filePath("photo_gallery.db");
    {
        Database db;
        QVERIFY(db.open(path));
        QVERIFY(db.addFavorite("/lib/a.jpg", 100));
        QVERIFY(db.removeFavorite("/lib/a.jpg"));
        QVERIFY(db.addFavorite("/lib/b.jpg", 200));
        QVERIFY(db.saveNotes("/lib/a.jpg", {"beach", "sun"}, "  nice  "));
        const auto id = db.createVirtualAlbum("Trip");
        QVERIFY(id.has_value());
        QVERIFY(db.addToVirtualAlbum(*id, "/lib/a.jpg"));
        QVERIFY(db.addToVirtualAlbum(*id, "/lib/b.jpg"));
        QVERIFY(!db.createVirtualAlbum("Trip").has_value()); // UNIQUE name

        CachedPhoto p;
        p.path = "/lib/a.jpg";
        p.name = "a.jpg";
        p.album = "Vacation";
        p.sizeBytes = 1234;
        p.modifiedAt = 5555;
        p.isVideo = false;
        p.aspectRatio = 1.5;
        p.dateTaken = 1700000000000LL;
        QVERIFY(db.savePhotoCache({p}));

        QVERIFY(db.setDateOverride("/lib/a.jpg", 42));
        QVERIFY(db.setRotationOverride("/lib/a.jpg", -3));
        QVERIFY(db.addTrashItem({"/lib/.trash/1_a.jpg", "/lib/a.jpg", 999}));
    }
    {
        Database db;
        QVERIFY(db.open(path));
        QCOMPARE(db.favoritePaths(), QStringList{"/lib/b.jpg"});
        const auto notes = db.allNotes();
        QCOMPARE(notes.value("/lib/a.jpg").tags, QStringList({"beach", "sun"}));
        QCOMPARE(notes.value("/lib/a.jpg").comment, QString("nice"));
        const auto albums = db.virtualAlbums();
        QCOMPARE(albums.size(), 1);
        QCOMPARE(albums[0].name, QString("Trip"));
        QCOMPARE(db.virtualAlbumItems(albums[0].id).size(), 2);
        QCOMPARE(db.virtualAlbumCounts().value(albums[0].id), 2);
        const auto cache = db.loadPhotoCache();
        QCOMPARE(cache.size(), 1);
        QCOMPARE(cache[0].album, QString("Vacation"));
        QCOMPARE(cache[0].dateTaken.value_or(0), 1700000000000LL);
        QCOMPARE(cache[0].aspectRatio, 1.5);
        QCOMPARE(db.dateOverrides().value("/lib/a.jpg"), 42);
        QCOMPARE(db.rotationOverrides().value("/lib/a.jpg"), -3);
        QCOMPARE(db.trashItems().size(), 1);
        QCOMPARE(db.trashItems()[0].originalPath, QString("/lib/a.jpg"));

        QVERIFY(db.renameVirtualAlbum(albums[0].id, "Holiday"));
        QCOMPARE(db.virtualAlbums()[0].name, QString("Holiday"));
        QVERIFY(db.removeFromVirtualAlbum(albums[0].id, "/lib/b.jpg"));
        QCOMPARE(db.virtualAlbumItems(albums[0].id), QStringList{"/lib/a.jpg"});
        QVERIFY(db.deleteVirtualAlbum(albums[0].id));
        QVERIFY(db.virtualAlbums().isEmpty());

        QVERIFY(db.removeMissingPaths({"/lib/a.jpg"}));
        QCOMPARE(db.favoritePaths(), QStringList{"/lib/b.jpg"});
        QVERIFY(db.allNotes().isEmpty());
        QVERIFY(db.dateOverrides().isEmpty());
        QVERIFY(db.rotationOverrides().isEmpty());
        QVERIFY(db.clearDateOverride("/lib/b.jpg"));
        QVERIFY(db.removeTrashItem("/lib/.trash/1_a.jpg"));
        QVERIFY(db.trashItems().isEmpty());
    }
}

void TestDatabase::removesNotes()
{
    QTemporaryDir temp;
    const QString path = QDir(temp.path()).filePath("photo_gallery.db");
    Database db;
    QVERIFY(db.open(path));
    QVERIFY(db.saveNotes("/lib/a.jpg", {"beach"}, "note"));
    QVERIFY(db.allNotes().contains("/lib/a.jpg"));
    QVERIFY(db.removeNotes("/lib/a.jpg"));
    QVERIFY(db.allNotes().isEmpty());
    QVERIFY(db.removeNotes("/lib/missing.jpg"));
}

void TestDatabase::trimsSpacedTagsOnRead()
{
    QTemporaryDir temp;
    const QString path = QDir(temp.path()).filePath("photo_gallery.db");
    Database db;
    QVERIFY(db.open(path));
    sqlite3 *raw = nullptr;
    QCOMPARE(sqlite3_open(path.toUtf8().constData(), &raw), SQLITE_OK);
    QCOMPARE(sqlite3_exec(raw, "INSERT INTO notes (path, tags, comment) VALUES ('/lib/a.jpg', ' beach , ,summer ', ' hi ')",
                          nullptr, nullptr, nullptr), SQLITE_OK);
    sqlite3_close(raw);
    const auto notes = db.allNotes();
    QCOMPARE(notes.value("/lib/a.jpg").tags, QStringList({"beach", "summer"}));
    QCOMPARE(notes.value("/lib/a.jpg").comment, QString(" hi "));
}

void TestDatabase::migratesPathMetadata()
{
    QTemporaryDir temp;
    const QString path = QDir(temp.path()).filePath("photo_gallery.db");
    Database db;
    QVERIFY(db.open(path));
    const QString oldPath = "/lib/a.jpg";
    const QString newPath = "/lib/a_1.jpg";
    QVERIFY(db.addFavorite(oldPath, 10));
    QVERIFY(db.saveNotes(oldPath, {"t"}, "note"));
    QVERIFY(db.setDateOverride(oldPath, 20));
    QVERIFY(db.setRotationOverride(oldPath, 3));
    const auto albumId = db.createVirtualAlbum("Trip");
    QVERIFY(albumId.has_value());
    QVERIFY(db.addToVirtualAlbum(*albumId, oldPath));

    QVERIFY(db.migratePath(oldPath, newPath));
    QCOMPARE(db.favoritePaths(), QStringList{newPath});
    QCOMPARE(db.allNotes().value(newPath).comment, QString("note"));
    QVERIFY(!db.allNotes().contains(oldPath));
    QCOMPARE(db.dateOverrides().value(newPath), 20);
    QCOMPARE(db.rotationOverrides().value(newPath), 3);
    QCOMPARE(db.virtualAlbumItems(*albumId), QStringList{newPath});
    QVERIFY(!db.favoritePaths().contains(oldPath));
    QVERIFY(db.migratePath(newPath, newPath));
}

void TestDatabase::clearsTrash()
{
    QTemporaryDir temp;
    const QString path = QDir(temp.path()).filePath("photo_gallery.db");
    Database db;
    QVERIFY(db.open(path));
    QVERIFY(db.addTrashItem({"/lib/.trash/1_a.jpg", "/lib/a.jpg", 1}));
    QVERIFY(db.addTrashItem({"/lib/.trash/2_b.jpg", "/lib/b.jpg", 2}));
    QVERIFY(db.clearTrash());
    QVERIFY(db.trashItems().isEmpty());
}

void TestDatabase::rejectsNewerVersion()
{
    QTemporaryDir temp;
    const QString path = QDir(temp.path()).filePath("photo_gallery.db");
    sqlite3 *raw = nullptr;
    QCOMPARE(sqlite3_open(path.toUtf8().constData(), &raw), SQLITE_OK);
    sqlite3_exec(raw, "PRAGMA user_version = 10", nullptr, nullptr, nullptr);
    sqlite3_close(raw);

    Database db;
    QVERIFY(!db.open(path));
    QVERIFY(db.lastError().contains("10"));
}

void TestDatabase::migratesOldVersion()
{
    QTemporaryDir temp;
    const QString path = QDir(temp.path()).filePath("photo_gallery.db");
    sqlite3 *raw = nullptr;
    QCOMPARE(sqlite3_open(path.toUtf8().constData(), &raw), SQLITE_OK);
    const char *sql =
        "CREATE TABLE favorites (path TEXT PRIMARY KEY, added_at INTEGER NOT NULL);"
        "INSERT INTO favorites VALUES ('/keep.jpg', 1);"
        "PRAGMA user_version = 1;";
    QCOMPARE(sqlite3_exec(raw, sql, nullptr, nullptr, nullptr), SQLITE_OK);
    sqlite3_close(raw);

    Database db;
    QVERIFY2(db.open(path), qPrintable(db.lastError()));
    QCOMPARE(queryInt(path, "PRAGMA user_version"), 9);
    QCOMPARE(db.favoritePaths(), QStringList{"/keep.jpg"});
    QVERIFY(db.saveNotes("/keep.jpg", {"t"}, "c"));
    CachedPhoto p;
    p.path = "/keep.jpg";
    p.name = "keep.jpg";
    p.album = "";
    QVERIFY(db.savePhotoCache({p}));
    QCOMPARE(db.loadPhotoCache().size(), 1);
    QVERIFY(db.setRotationOverride("/keep.jpg", 1));
}

QTEST_MAIN(TestDatabase)
#include "tst_database.moc"
