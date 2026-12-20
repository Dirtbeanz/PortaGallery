#include "diagnostics.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class TestDiagnostics : public QObject {
    Q_OBJECT

private slots:
    void startCreatesSessionFileAndLogAppendsTimestampedLines();
    void rotationKeepsOnlyTheAllowedLogFiles();
    void logTruncatesWhenOverSizeLimit();
};

static QByteArray readAll(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}

static void writeText(const QString &path, const QByteArray &data)
{
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(data);
}

void TestDiagnostics::startCreatesSessionFileAndLogAppendsTimestampedLines()
{
    QTemporaryDir temp;
    const qint64 now = 1700000000000LL;
    DiagnosticLog log(temp.path(), DiagnosticLog::MaxBytes, DiagnosticLog::MaxFiles, [now] { return now; });
    const QString file = log.start();
    QVERIFY(!file.isEmpty());
    QCOMPARE(file, log.logPath());
    QVERIFY(QString::fromUtf8(readAll(file)).contains(QStringLiteral("--- PortaGallery session ")));

    log.log(QStringLiteral("hello"));
    log.recordScanSummary(QStringLiteral("/lib"), 3, 2, 1);
    const QString text = QString::fromUtf8(readAll(file));
    QVERIFY(text.contains(QStringLiteral(" hello\n")));
    QVERIFY(text.contains(QStringLiteral(" SCAN library=/lib scanned=3 cacheLoaded=2 duplicates=1\n")));
    QCOMPARE(file, log.logPath());
}

void TestDiagnostics::rotationKeepsOnlyTheAllowedLogFiles()
{
    QTemporaryDir temp;
    const QString dir = temp.path();
    writeText(QDir(dir).filePath("portagallery-2020-01-01T00-00-00.log"), "oldest");
    writeText(QDir(dir).filePath("portagallery-2021-01-01T00-00-00.log"), "older");
    writeText(QDir(dir).filePath("portagallery-2022-01-01T00-00-00.log"), "old");
    DiagnosticLog log(dir, DiagnosticLog::MaxBytes, 2, [] { return 1700000000000LL; });
    const QString file = log.start();
    QVERIFY(!file.isEmpty());
    const QStringList logs = QDir(dir).entryList({QStringLiteral("*.log")}, QDir::Files);
    QCOMPARE(logs.size(), 2);
    QVERIFY(logs.contains(QFileInfo(file).fileName()));
    QVERIFY(QFileInfo::exists(QDir(dir).filePath("portagallery-2022-01-01T00-00-00.log")));
    QVERIFY(!QFileInfo::exists(QDir(dir).filePath("portagallery-2020-01-01T00-00-00.log")));
    QVERIFY(!QFileInfo::exists(QDir(dir).filePath("portagallery-2021-01-01T00-00-00.log")));
}

void TestDiagnostics::logTruncatesWhenOverSizeLimit()
{
    QTemporaryDir temp;
    DiagnosticLog log(temp.path(), 50, DiagnosticLog::MaxFiles, [] { return 1700000000000LL; });
    const QString file = log.start();
    QVERIFY(!file.isEmpty());
    writeText(file, QByteArray(200, 'x'));
    log.log(QStringLiteral("after truncation"));
    const QString text = QString::fromUtf8(readAll(file));
    QVERIFY(text.startsWith(QStringLiteral("--- log truncated (size limit) ---\n")));
    QVERIFY(text.contains(QStringLiteral("after truncation")));
}

QTEST_MAIN(TestDiagnostics)
#include "tst_diagnostics.moc"
