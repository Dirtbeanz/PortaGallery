#pragma once

#include "scanner.h"

#include <QSize>
#include <QString>
#include <optional>

/** Thumbnail cache key: FNV-1a 32-bit over UTF-16 code units, lowercase hex. */
namespace ThumbnailKey {
QString key(const QString &path, qint64 sizeBytes, qint64 modifiedAtMs);
QString targetPath(const QString &dir, const PhotoItem &item);
}

/**
 * Trusted aspect ratio for the cached-thumbnail check. Unknown ratios and
 * video frames return -1.0 so the check falls back to the original file.
 */
double trustedRatioFor(const PhotoItem &item);

/** Thumbnail cache folder. Rules: spec section 3.4. */
class ThumbnailCache {
public:
    static constexpr int EmbeddedMinSide = 128;
    static constexpr int EmbeddedMaxBytes = 2 * 1024 * 1024;
    static constexpr double RatioTolerance = 0.05;

    explicit ThumbnailCache(const QString &dir);

    QString targetFor(const PhotoItem &item) const;
    /** Returns the cached JPEG path, generating it when needed. */
    QString get(const PhotoItem &item, double trustedRatio = -1.0) const;
    static QSize scaledSizeFor(int width, int height, int longestSide = 320);

private:
    bool cachedIsValid(const QString &target, const PhotoItem &item, double trustedRatio) const;
    QByteArray makeThumbnail(const PhotoItem &item) const;
    static bool writeAtomically(const QString &target, const QByteArray &bytes);

    QString m_dir;
};
