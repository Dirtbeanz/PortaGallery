#include "diagnostics.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSysInfo>

DiagnosticLog::DiagnosticLog(const QString &logDir, int maxBytes, int maxFiles,
                             std::function<qint64()> clock)
    : m_logDir(logDir), m_maxBytes(maxBytes), m_maxFiles(maxFiles), m_clock(std::move(clock))
{
}

qint64 DiagnosticLog::now() const
{
    return m_clock ? m_clock() : QDateTime::currentMSecsSinceEpoch();
}

QString DiagnosticLog::start()
{
    if (!m_file.isEmpty())
        return m_file;
    if (!QDir().mkpath(m_logDir))
        return {};
    const QString stamp = QDateTime::fromMSecsSinceEpoch(now())
                              .toString(QStringLiteral("yyyy-MM-dd'T'HH-mm-ss"));
    const QString candidate = QDir(m_logDir).filePath(QStringLiteral("portagallery-%1.log").arg(stamp));
    rotate(QFileInfo(candidate).fileName());
    QFile file(candidate);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return {};
    const QString header = QStringLiteral("--- PortaGallery session %1 (%2 %3) ---\n")
                               .arg(stamp, QSysInfo::kernelType(), QSysInfo::kernelVersion());
    file.write(header.toUtf8());
    file.close();
    m_file = candidate;
    return m_file;
}

void DiagnosticLog::rotate(const QString &keepName)
{
    const QFileInfoList files = QDir(m_logDir).entryInfoList(
        {QStringLiteral("*.log")}, QDir::Files, QDir::Name | QDir::Reversed);
    int kept = 0;
    for (const QFileInfo &info : files) {
        if (info.fileName() == keepName)
            continue;
        kept++;
        if (kept >= m_maxFiles)
            QFile::remove(info.absoluteFilePath());
    }
}

void DiagnosticLog::log(const QString &message)
{
    if (m_file.isEmpty())
        return;
    const QString timestamp = QDateTime::fromMSecsSinceEpoch(now())
                                  .toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:ss"));
    if (QFileInfo(m_file).size() > m_maxBytes) {
        QFile file(m_file);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return;
        file.write("--- log truncated (size limit) ---\n");
        file.close();
    }
    QFile file(m_file);
    if (!file.open(QIODevice::Append))
        return;
    file.write(QStringLiteral("%1 %2\n").arg(timestamp, message).toUtf8());
}

void DiagnosticLog::recordScanSummary(const QString &libraryPath, int scannedCount, int cacheCount,
                                      int duplicateCount)
{
    log(QStringLiteral("SCAN library=%1 scanned=%2 cacheLoaded=%3 duplicates=%4")
            .arg(libraryPath)
            .arg(scannedCount)
            .arg(cacheCount)
            .arg(duplicateCount));
}
