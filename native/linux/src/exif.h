#pragma once

#include "gps.h"

#include <QByteArray>
#include <QString>
#include <optional>

struct Dimensions {
    int width = 0;
    int height = 0;
    bool isValid() const { return width > 0 && height > 0; }
};

struct EmbeddedThumbnail {
    QByteArray bytes;
    int width = 0;
    int height = 0;
    int orientation = 1;
};

struct ImageMetadata {
    std::optional<qint64> dateTakenMs;
    Dimensions dimensions;
    std::optional<GeoPoint> gps;
    /** True when the GPS block may exist past the header read. */
    bool gpsTruncated = false;
};

/** EXIF date, orientation, dimensions, and embedded thumbnail readers. */
namespace Exif {

QByteArray readPrefix(const QString &path, qint64 maxBytes);

bool isJpeg(const QByteArray &bytes);
bool isHeic(const QByteArray &bytes);

/** JPEG EXIF or HEIC/HEIF capture date in Unix milliseconds, or nullopt.
 *  Order: Original, Digitized, DateTime. */
std::optional<qint64> readDateTaken(const QString &path);
/** Capture date and display dimensions with one open and one header read. */
ImageMetadata readMetadata(const QString &path);
/** GPS point from JPEG EXIF, or nullopt when missing or invalid. */
std::optional<GeoPoint> parseJpegGps(const QByteArray &header);
std::optional<GeoPoint> readGps(const QString &path);
/** Capture date from a HEIC/HEIF container's Exif item, or nullopt. */
std::optional<qint64> readHeicDate(const QString &path);
std::optional<qint64> parseJpegDate(const QByteArray &header);
std::optional<qint64> parseTiffDate(const QByteArray &data, int tiff);

int readOrientation(const QString &path);
int parseOrientation(const QByteArray &data, int start, int length);

/** Display dimensions for JPEG, HEIC/HEIF, and TIFF-based RAW, with orientation applied. */
Dimensions readDimensions(const QString &path);
Dimensions dimensionsFromJpeg(const QByteArray &header);
/** HEIC/HEIF primary image size from ispe/irot, swapped for EXIF orientation 5..8. */
Dimensions dimensionsFromHeic(const QByteArray &header);
/** TIFF-based RAW (DNG, CR2, NEF, ARW, ORF) size, swapped for EXIF orientation 5..8. */
Dimensions dimensionsFromTiffRaw(const QByteArray &header);
Dimensions jpegDimensionsRaw(const QByteArray &bytes);

std::optional<EmbeddedThumbnail> readEmbeddedThumbnail(const QString &path);

} // namespace Exif
