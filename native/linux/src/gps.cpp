#include "gps.h"

#include "photoinfo.h"

#include <QFileInfo>
#include <cmath>

namespace Gps {

bool isCandidate(const QString &path)
{
    static const QStringList extensions = {
        QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("jpe"),
        QStringLiteral("jfif"), QStringLiteral("tif"), QStringLiteral("tiff"),
    };
    const QString ext = QFileInfo(path).suffix().toLower();
    return extensions.contains(ext);
}

std::optional<GeoPoint> read(const QString &path)
{
    if (!QFileInfo(path).isFile())
        return std::nullopt;
    const PhotoMetadata meta = PhotoInfo::read(path);
    if (!meta.gpsLatitude || !meta.gpsLongitude)
        return std::nullopt;
    const double lat = *meta.gpsLatitude;
    const double lon = *meta.gpsLongitude;
    if (!std::isfinite(lat) || !std::isfinite(lon) || lat < -90.0 || lat > 90.0 ||
        lon < -180.0 || lon > 180.0 || (lat == 0.0 && lon == 0.0)) {
        return std::nullopt;
    }
    return GeoPoint{lat, lon};
}

} // namespace Gps
