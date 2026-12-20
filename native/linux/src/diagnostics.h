#pragma once

#include <QString>
#include <functional>

/**
 * Bounded diagnostic log next to the config folder. Matches the Flutter
 * DiagnosticLogService limits: 512 KB per file and at most 2 log files.
 */
class DiagnosticLog {
public:
    static constexpr int MaxBytes = 512 * 1024;
    static constexpr int MaxFiles = 2;

    explicit DiagnosticLog(const QString &logDir, int maxBytes = MaxBytes,
                           int maxFiles = MaxFiles, std::function<qint64()> clock = {});

    /** Path of the active session log, or empty when no log is open. */
    QString logPath() const { return m_file; }

    /** Creates the session log file and prunes old logs. Returns the path or empty. */
    QString start();

    void log(const QString &message);
    void recordScanSummary(const QString &libraryPath, int scannedCount, int cacheCount,
                           int duplicateCount);

private:
    void rotate(const QString &keepName);
    qint64 now() const;

    QString m_logDir;
    int m_maxBytes;
    int m_maxFiles;
    std::function<qint64()> m_clock;
    QString m_file;
};
