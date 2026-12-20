#include "report.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QStringList>
#include <algorithm>

namespace BackupReport {

QString cell(const QString &value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('"'), QLatin1String("\"\""));
    return QLatin1Char('"') + escaped + QLatin1Char('"');
}

QString formatDate(qint64 ms, std::optional<int> utcOffsetSeconds)
{
    QDateTime dt = QDateTime::fromMSecsSinceEpoch(ms);
    if (utcOffsetSeconds)
        dt = dt.toOffsetFromUtc(*utcOffsetSeconds);
    else
        dt = dt.toLocalTime();
    QString out = dt.toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss"));
    const int msec = dt.time().msec();
    if (msec != 0)
        out += QStringLiteral(".%1").arg(msec, 3, 10, QLatin1Char('0'));
    return out;
}

QString csv(const QVector<PhotoItem> &photos, std::optional<int> utcOffsetSeconds)
{
    QStringList lines;
    lines.reserve(photos.size() + 1);
    lines << QString::fromLatin1(kHeader);
    for (const PhotoItem &p : photos) {
        const QString album = p.album.isEmpty() ? QStringLiteral("Photos") : p.album;
        lines << QStringLiteral("%1,%2,%3,%4,%5,%6")
                     .arg(cell(p.path), cell(p.name), cell(album),
                          p.isVideo ? QStringLiteral("video") : QStringLiteral("photo"))
                     .arg(p.sizeBytes)
                     .arg(formatDate(p.modifiedAtMs, utcOffsetSeconds));
    }
    return lines.join(QLatin1Char('\n'));
}

Summary summary(const QVector<PhotoItem> &photos)
{
    Summary out;
    QHash<QString, int> counts;
    for (const PhotoItem &p : photos) {
        out.totalBytes += p.sizeBytes;
        if (p.isVideo)
            out.videos++;
        const QString album = p.album.isEmpty() ? QStringLiteral("Photos") : p.album;
        counts[album]++;
    }
    out.total = photos.size();
    out.photos = photos.size() - out.videos;
    for (auto it = counts.constBegin(); it != counts.constEnd(); ++it)
        out.albums.push_back({it.key(), it.value()});
    std::sort(out.albums.begin(), out.albums.end(), [](const auto &a, const auto &b) {
        if (a.second != b.second)
            return a.second > b.second;
        return a.first < b.first;
    });
    return out;
}

std::optional<QString> write(const QVector<PhotoItem> &photos, const QString &targetPath,
                             std::optional<int> utcOffsetSeconds)
{
    const QFileInfo target(targetPath);
    if (!QDir().mkpath(target.absolutePath()))
        return std::nullopt;
    QFile file(targetPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return std::nullopt;
    const QByteArray data = csv(photos, utcOffsetSeconds).toUtf8();
    if (file.write(data) != data.size())
        return std::nullopt;
    file.close();
    return target.absoluteFilePath();
}

} // namespace BackupReport
