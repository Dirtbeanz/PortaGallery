#include "duplicates.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

class TestDuplicates : public QObject {
    Q_OBJECT

private slots:
    void fnv1a64MatchesFlutterKnownValues();
    void groupsIdenticalFilesAndIgnoresUniqueFiles();
    void sameSizeDifferentContentIsNotDuplicate();
    void differentSizesReportNoCandidates();
    void largeFilesWithSameHeadAndTailMatchAndMiddleDoesNotCount();
    void missingFileIsSkipped();
    void usesCachedSignaturesAndStoresMisses();
};

static PhotoItem item(const QString &path)
{
    PhotoItem photo;
    photo.path = path;
    photo.name = QFileInfo(path).fileName();
    photo.album = QString();
    photo.sizeBytes = QFileInfo(path).size();
    photo.modifiedAtMs = QFileInfo(path).lastModified().toMSecsSinceEpoch();
    return photo;
}

static void writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(data);
}

void TestDuplicates::fnv1a64MatchesFlutterKnownValues()
{
    QCOMPARE(DuplicateFinder::fnv1a64(QByteArray()), QStringLiteral("cbf29ce484222325"));
    QCOMPARE(DuplicateFinder::fnv1a64(QByteArray(1, '\0')), QStringLiteral("af63bd4c8601b7df"));
    QCOMPARE(DuplicateFinder::fnv1a64(QByteArray(1, '\1')), QStringLiteral("af63bc4c8601b62c"));
    QCOMPARE(DuplicateFinder::fnv1a64(QByteArray("abc")), QStringLiteral("e71fa2190541574b"));
}

void TestDuplicates::groupsIdenticalFilesAndIgnoresUniqueFiles()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    QByteArray content(1000, '\0');
    for (int i = 0; i < content.size(); i++)
        content[i] = char(i % 256);
    QByteArray unique(1000, '\0');
    for (int i = 0; i < unique.size(); i++)
        unique[i] = char((i * 7) % 256);
    const QString a = QDir(root).filePath("a.jpg");
    const QString b = QDir(root).filePath("b.jpg");
    const QString u = QDir(root).filePath("unique.jpg");
    writeFile(a, content);
    writeFile(b, content);
    writeFile(u, unique);

    QVector<QPair<int, int>> progress;
    const auto groups = DuplicateFinder::findDuplicates({item(a), item(b), item(u)}, [&](int s, int t) {
        progress.push_back({s, t});
    });

    QCOMPARE(groups.size(), 1);
    QCOMPARE(groups.first().size(), 2);
    QStringList names;
    for (const PhotoItem &p : groups.first())
        names << p.name;
    names.sort();
    QCOMPARE(names, QStringList({"a.jpg", "b.jpg"}));
    QCOMPARE(progress.last(), qMakePair(3, 3));
}

void TestDuplicates::sameSizeDifferentContentIsNotDuplicate()
{
    QTemporaryDir temp;
    const QString x = QDir(temp.path()).filePath("x.jpg");
    const QString y = QDir(temp.path()).filePath("y.jpg");
    writeFile(x, QByteArray(500, '\1'));
    writeFile(y, QByteArray(500, '\2'));
    QVERIFY(DuplicateFinder::findDuplicates({item(x), item(y)}).isEmpty());
}

void TestDuplicates::differentSizesReportNoCandidates()
{
    QTemporaryDir temp;
    const QString one = QDir(temp.path()).filePath("one.jpg");
    const QString two = QDir(temp.path()).filePath("two.jpg");
    writeFile(one, QByteArray("\1\2\3", 3));
    writeFile(two, QByteArray("\1\2\3\4", 4));
    QVector<QPair<int, int>> progress;
    const auto groups = DuplicateFinder::findDuplicates({item(one), item(two)}, [&](int s, int t) {
        progress.push_back({s, t});
    });
    QVERIFY(groups.isEmpty());
    QCOMPARE(progress.size(), 1);
    QCOMPARE(progress.first(), qMakePair(0, 0));
}

void TestDuplicates::largeFilesWithSameHeadAndTailMatchAndMiddleDoesNotCount()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    const QByteArray head(65536, '\7');
    const QByteArray tail(65536, '\11');
    QByteArray first = head + QByteArray(10000, '\1') + tail;
    QByteArray second = head + QByteArray(10000, '\2') + tail;
    QByteArray third = head + QByteArray(10000, '\3') + QByteArray(65536, '\10');
    const QString p1 = QDir(root).filePath("big1.jpg");
    const QString p2 = QDir(root).filePath("big2.jpg");
    const QString p3 = QDir(root).filePath("big3.jpg");
    writeFile(p1, first);
    writeFile(p2, second);
    writeFile(p3, third);

    const auto groups = DuplicateFinder::findDuplicates({item(p1), item(p2), item(p3)});
    QCOMPARE(groups.size(), 1);
    QCOMPARE(groups.first().size(), 2);
    QStringList names;
    for (const PhotoItem &p : groups.first())
        names << p.name;
    names.sort();
    QCOMPARE(names, QStringList({"big1.jpg", "big2.jpg"}));

    const auto sig = DuplicateFinder::signature(p1);
    QVERIFY(sig.has_value());
    QVERIFY(sig->startsWith(QStringLiteral("%1_").arg(first.size())));
    const QStringList parts = sig->split('_');
    QCOMPARE(parts.size(), 3);
    QVERIFY(!parts.last().isEmpty());
}

void TestDuplicates::missingFileIsSkipped()
{
    PhotoItem missing;
    missing.path = QStringLiteral("/no/such/file.jpg");
    missing.sizeBytes = 10;
    PhotoItem missing2 = missing;
    missing2.path = QStringLiteral("/also/missing.jpg");
    QVERIFY(DuplicateFinder::findDuplicates({missing, missing2}).isEmpty());
}

void TestDuplicates::usesCachedSignaturesAndStoresMisses()
{
    QTemporaryDir temp;
    const QString root = temp.path();
    QByteArray content(1000, '\0');
    for (int i = 0; i < content.size(); i++)
        content[i] = char(i % 256);
    QByteArray other(1000, '\0');
    for (int i = 0; i < other.size(); i++)
        other[i] = char((i * 7 + 3) % 256);
    const QString a = QDir(root).filePath("a.jpg");
    const QString b = QDir(root).filePath("b.jpg");
    const QString c = QDir(root).filePath("c.jpg");
    const QString d = QDir(root).filePath("d.jpg");
    writeFile(a, content);
    writeFile(b, content);
    writeFile(c, other);
    writeFile(d, other);
    const QVector<PhotoItem> photos = {item(a), item(b), item(c), item(d)};

    QHash<QString, QString> stored;
    QVector<QPair<QString, QString>> seen;
    const auto first = DuplicateFinder::findDuplicates(
        photos, {}, {},
        [&](const PhotoItem &photo, const QString &sig) {
            stored.insert(photo.path, sig);
            seen.push_back({photo.path, sig});
        });
    QCOMPARE(first.size(), 2);
    QCOMPARE(seen.size(), 4);
    QCOMPARE(stored.size(), 4);
    QVERIFY(stored[a].startsWith(QStringLiteral("1000_")));
    QCOMPARE(stored[a], stored[b]);
    QCOMPARE(stored[c], stored[d]);
    QVERIFY(stored[a] != stored[c]);

    int storeCalls = 0;
    QVector<QString> lookups;
    const auto second = DuplicateFinder::findDuplicates(
        photos, {},
        [&](const PhotoItem &photo) -> std::optional<QString> {
            lookups.push_back(photo.path);
            const auto it = stored.constFind(photo.path);
            return it == stored.cend() ? std::nullopt : std::optional<QString>(*it);
        },
        [&](const PhotoItem &, const QString &) { storeCalls++; });
    QCOMPARE(second.size(), first.size());
    QCOMPARE(storeCalls, 0);
    QCOMPARE(lookups.size(), 4);

    // A miss for one changed file hashes only that file and stores its new value.
    stored.remove(a);
    int secondStoreCalls = 0;
    QString restoredPath;
    const auto third = DuplicateFinder::findDuplicates(
        photos, {},
        [&](const PhotoItem &photo) -> std::optional<QString> {
            const auto it = stored.constFind(photo.path);
            return it == stored.cend() ? std::nullopt : std::optional<QString>(*it);
        },
        [&](const PhotoItem &photo, const QString &sig) {
            secondStoreCalls++;
            restoredPath = photo.path;
            stored.insert(photo.path, sig);
        });
    QCOMPARE(third.size(), 2);
    QCOMPARE(secondStoreCalls, 1);
    QCOMPARE(restoredPath, a);
}

QTEST_MAIN(TestDuplicates)
#include "tst_duplicates.moc"
