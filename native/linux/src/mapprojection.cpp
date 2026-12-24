#include "mapprojection.h"

#include <QPair>
#include <algorithm>
#include <cmath>

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kMaxLat = 85.05112878;
}

namespace MapProjection {

double clampZoom(double zoom)
{
    if (std::isnan(zoom))
        return kMinZoom;
    return std::clamp(zoom, kMinZoom, kMaxZoom);
}

double clampLat(double lat)
{
    return std::clamp(lat, -kMaxLat, kMaxLat);
}

double normalizeLon(double lon)
{
    double l = lon;
    while (l > 180.0)
        l -= 360.0;
    while (l < -180.0)
        l += 360.0;
    return l;
}

double worldSize(double zoom)
{
    return kTileSize * std::pow(2.0, zoom);
}

ScreenPoint projectNormalized(double lat, double lon)
{
    const double x = (normalizeLon(lon) + 180.0) / 360.0;
    const double rad = clampLat(lat) * kPi / 180.0;
    const double y = (1.0 - std::log(std::tan(rad) + 1.0 / std::cos(rad)) / kPi) / 2.0;
    return {x, y};
}

ScreenPoint project(double lat, double lon, double zoom)
{
    const ScreenPoint n = projectNormalized(lat, lon);
    const double size = worldSize(zoom);
    return {n.x * size, n.y * size};
}

GeoCoord unproject(const ScreenPoint &point, double zoom)
{
    const double size = worldSize(zoom);
    const double lon = point.x / size * 360.0 - 180.0;
    const double n = kPi - 2.0 * kPi * point.y / size;
    const double lat = std::atan(std::sinh(n)) * 180.0 / kPi;
    return {clampLat(lat), normalizeLon(lon)};
}

ScreenPoint toScreen(double lat, double lon, const GeoCoord &center, double zoom,
                     double widthPx, double heightPx)
{
    const double z = clampZoom(zoom);
    const double size = worldSize(z);
    const ScreenPoint c = projectNormalized(center.lat, center.lon);
    const ScreenPoint p = projectNormalized(lat, lon);
    return {(p.x - c.x) * size + widthPx / 2.0, (p.y - c.y) * size + heightPx / 2.0};
}

GeoCoord pan(const GeoCoord &center, double dxPx, double dyPx, double zoom)
{
    const double z = clampZoom(zoom);
    const ScreenPoint c = project(center.lat, center.lon, z);
    return unproject({c.x - dxPx, c.y - dyPx}, z);
}

GeoCoord zoomAround(const GeoCoord &center, double oldZoom, double newZoom, double anchorX,
                    double anchorY, double widthPx, double heightPx)
{
    const double oldZ = clampZoom(oldZoom);
    const double newZ = clampZoom(newZoom);
    const ScreenPoint c = project(center.lat, center.lon, oldZ);
    const ScreenPoint topLeft{c.x - widthPx / 2.0, c.y - heightPx / 2.0};
    const GeoCoord anchor = unproject({topLeft.x + anchorX, topLeft.y + anchorY}, oldZ);
    const ScreenPoint p = project(anchor.lat, anchor.lon, newZ);
    return unproject({p.x - anchorX + widthPx / 2.0, p.y - anchorY + heightPx / 2.0}, newZ);
}

QVector<MapTile> visibleTiles(const GeoCoord &center, double zoom, double widthPx, double heightPx)
{
    const double z = clampZoom(zoom);
    const int tileZoom = std::clamp(static_cast<int>(std::floor(z)), 0, 19);
    const double tilePx = kTileSize * std::pow(2.0, z - tileZoom);
    const ScreenPoint c = project(center.lat, center.lon, z);
    const double left = c.x - widthPx / 2.0;
    const double top = c.y - heightPx / 2.0;
    const int count = 1 << tileZoom;
    const int minX = std::max(0, static_cast<int>(std::floor(left / tilePx)));
    const int maxX = std::min(count - 1, static_cast<int>(std::floor((left + widthPx) / tilePx)));
    const int minY = std::max(0, static_cast<int>(std::floor(top / tilePx)));
    const int maxY = std::min(count - 1, static_cast<int>(std::floor((top + heightPx) / tilePx)));
    if (minX > maxX || minY > maxY)
        return {};
    QVector<MapTile> out;
    for (int ty = minY; ty <= maxY; ty++) {
        for (int tx = minX; tx <= maxX; tx++)
            out.push_back({tileZoom, tx, ty});
    }
    return out;
}

QPair<ScreenPoint, double> tileRect(const MapTile &tile, const GeoCoord &center, double zoom,
                                    double widthPx, double heightPx)
{
    const double z = clampZoom(zoom);
    const double tilePx = kTileSize * std::pow(2.0, z - tile.zoom);
    const ScreenPoint c = project(center.lat, center.lon, z);
    const double left = c.x - widthPx / 2.0;
    const double top = c.y - heightPx / 2.0;
    return {{tile.x * tilePx - left, tile.y * tilePx - top}, tilePx};
}

} // namespace MapProjection
