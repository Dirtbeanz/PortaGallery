#include "duplicates.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <algorithm>

namespace DuplicateFinder {

QString fnv1a64(const QByteArray &bytes)
{
    quint64 hash = 0xcbf29ce484222325ULL;
    for (char c : bytes) {
        hash ^= static_cast<unsigned char>(c);
        hash *= 0x100000001b3ULL;
    }
    return QString::number(hash, 16);
}

std::optional<QString> signature(const QString &path)
{
    QFile file(path);
    if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly))
        return std::nullopt;
    const qint64 length = file.size();
    const QByteArray head = file.read(qMin<qint64>(kChunk, length));
    if (head.size() != qMin<qint64>(kChunk, length))
        return std::nullopt;
    QString tailHash;
    if (length > kChunk) {
        if (!file.seek(length - kChunk))
            return std::nullopt;
        const QByteArray tail = file.read(kChunk);
        if (tail.size() != kChunk)
            return std::nullopt;
        tailHash = fnv1a64(tail);
    }
    return QStringLiteral("%1_%2_%3").arg(length).arg(fnv1a64(head), tailHash);
}

QVector<QVector<PhotoItem>> findDuplicates(
    const QVector<PhotoItem> &photos, const std::function<void(int, int)> &onProgress,
    const std::function<std::optional<QString>(const PhotoItem &)> &lookup,
    const std::function<void(const PhotoItem &, const QString &)> &store)
{
    QVector<qint64> sizeOrder;
    QHash<qint64, QVector<PhotoItem>> bySize;
    for (const PhotoItem &photo : photos) {
        if (!bySize.contains(photo.sizeBytes))
            sizeOrder.push_back(photo.sizeBytes);
        bySize[photo.sizeBytes].push_back(photo);
    }
    QVector<PhotoItem> candidates;
    for (qint64 size : sizeOrder) {
        const QVector<PhotoItem> &group = bySize[size];
        if (group.size() > 1)
            candidates += group;
    }
    if (candidates.isEmpty()) {
        if (onProgress)
            onProgress(0, 0);
        return {};
    }

    QStringList hashOrder;
    QHash<QString, QVector<PhotoItem>> byHash;
    int scanned = 0;
    for (const PhotoItem &photo : candidates) {
        std::optional<QString> sig;
        if (lookup)
            sig = lookup(photo);
        if (!sig) {
            sig = signature(photo.path);
            if (sig && store)
                store(photo, *sig);
        }
        if (sig) {
            if (!byHash.contains(*sig))
                hashOrder << *sig;
            byHash[*sig].push_back(photo);
        }
        scanned++;
        if (onProgress)
            onProgress(scanned, candidates.size());
    }

    QVector<QVector<PhotoItem>> groups;
    for (const QString &sig : hashOrder) {
        if (byHash[sig].size() > 1)
            groups.push_back(byHash[sig]);
    }
    std::stable_sort(groups.begin(), groups.end(), [](const QVector<PhotoItem> &a, const QVector<PhotoItem> &b) {
        return a.size() > b.size();
    });
    return groups;
}

} // namespace DuplicateFinder
