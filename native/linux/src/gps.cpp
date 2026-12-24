#include "gps.h"

#include "exif.h"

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
    return Exif::readGps(path);
}

QString encode(const std::optional<GeoPoint> &point)
{
    if (!point)
        return QString();
    return QStringLiteral("%1,%2")
        .arg(QString::number(point->lat, 'g', 17), QString::number(point->lon, 'g', 17));
}

std::optional<GeoPoint> decode(const QString &value)
{
    if (value.isEmpty())
        return std::nullopt;
    const QStringList parts = value.split(QLatin1Char(','));
    if (parts.size() != 2)
        return std::nullopt;
    bool latOk = false;
    bool lonOk = false;
    const double lat = parts[0].toDouble(&latOk);
    const double lon = parts[1].toDouble(&lonOk);
    if (!latOk || !lonOk || !std::isfinite(lat) || !std::isfinite(lon) || lat < -90.0 ||
        lat > 90.0 || lon < -180.0 || lon > 180.0 || (lat == 0.0 && lon == 0.0)) {
        return std::nullopt;
    }
    return GeoPoint{lat, lon};
}

} // namespace Gps
