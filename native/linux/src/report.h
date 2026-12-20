#pragma once

#include "scanner.h"

#include <QPair>
#include <QString>
#include <QVector>
#include <optional>

/** CSV backup report and library summary, same columns as the Flutter app. */
namespace BackupReport {

inline constexpr auto kHeader = "path,name,album,type,size_bytes,date_modified";

struct Summary {
    int total = 0;
    int photos = 0;
    int videos = 0;
    qint64 totalBytes = 0;
    QVector<QPair<QString, int>> albums;
};

QString cell(const QString &value);

/** ISO local date-time. Empty offset means local time; otherwise offset from UTC in seconds. */
QString formatDate(qint64 ms, std::optional<int> utcOffsetSeconds = std::nullopt);

QString csv(const QVector<PhotoItem> &photos, std::optional<int> utcOffsetSeconds = std::nullopt);

Summary summary(const QVector<PhotoItem> &photos);

/** Writes the CSV file, creating parent folders. Null on failure. */
std::optional<QString> write(const QVector<PhotoItem> &photos, const QString &targetPath,
                             std::optional<int> utcOffsetSeconds = std::nullopt);

} // namespace BackupReport
