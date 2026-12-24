#pragma once

#include "gps.h"

#include <QHash>
#include <QMetaType>
#include <QString>
#include <QVector>
#include <functional>
#include <optional>

struct PhotoItem {
    QString path;
    QString name;
    QString album; ///< Folder path relative to the library root, or empty at root.
    qint64 sizeBytes = 0;
    qint64 modifiedAtMs = 0;
    bool isVideo = false;
    double aspectRatio = 1.0;
    bool aspectRatioKnown = false; ///< True when dimensions were read from metadata.
    std::optional<qint64> dateTakenMs;
};
Q_DECLARE_METATYPE(PhotoItem)
Q_DECLARE_METATYPE(QVector<PhotoItem>)

/**
 * Walks a library folder and returns supported files. Rules: spec section 4.
 * Does not follow symlinks. Skips hidden names unless showHidden.
 * Skips folders with .nomedia unless showHidden. Always skips .trash at root.
 */
class Scanner {
public:
    using GpsCallback =
        std::function<void(const PhotoItem &item, const std::optional<GeoPoint> &gps)>;

    explicit Scanner(bool showHidden = false);

    /**
     * [cached] contains earlier results keyed by path. Entries whose size,
     * modified time, and media type still match are reused without reading
     * the file. New or changed files are read from disk. [onGps] gets the
     * GPS result for each read JPEG candidate so the native cache can keep
     * it without a second file read.
     */
    QVector<PhotoItem> scan(const QString &rootPath,
                            const QHash<QString, PhotoItem> &cached = {},
                            const GpsCallback &onGps = {}) const;

private:
    bool m_showHidden;
};
