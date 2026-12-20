#pragma once

#include <QString>
#include <optional>

/** A photo location from EXIF GPS tags. */
struct GeoPoint {
    double lat = 0.0;
    double lon = 0.0;
};

/** Reads GPS coordinates for the map view. Spec: GPS from JPEG EXIF only. */
namespace Gps {

bool isCandidate(const QString &path);
std::optional<GeoPoint> read(const QString &path);

} // namespace Gps
