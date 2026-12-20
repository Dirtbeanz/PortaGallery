#pragma once

#include <QString>
#include <optional>

/** Camera metadata shown in the viewer info panel. Matches Flutter/Android fields. */
struct PhotoMetadata {
    int width = 0;
    int height = 0;
    std::optional<qint64> dateTakenMs;
    QString cameraMake;
    QString cameraModel;
    QString iso;
    QString aperture;
    QString shutterSpeed;
    QString focalLength;
    std::optional<double> gpsLatitude;
    std::optional<double> gpsLongitude;
};

/** Reads JPEG EXIF details (make, model, ISO, aperture, shutter, focal, GPS)
 *  and capture dates from JPEG, HEIC and MP4/MOV video files. */
namespace PhotoInfo {
PhotoMetadata read(const QString &path);
}
