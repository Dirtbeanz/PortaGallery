#pragma once

#include <QHashFunctions>
#include <QPair>
#include <QVector>

struct GeoCoord {
    double lat = 0.0;
    double lon = 0.0;
};

/** Pixel position relative to the top-left corner of the map view. */
struct ScreenPoint {
    double x = 0.0;
    double y = 0.0;
};

struct MapTile {
    int zoom = 0;
    int x = 0;
    int y = 0;

    bool operator==(const MapTile &other) const
    {
        return zoom == other.zoom && x == other.x && y == other.y;
    }
};

inline size_t qHash(const MapTile &tile, size_t seed = 0)
{
    return qHashMulti(seed, tile.zoom, tile.x, tile.y);
}

/** Web Mercator projection for the online OSM tile map. Pure math, matching Android. */
namespace MapProjection {

inline constexpr double kTileSize = 256.0;
inline constexpr double kMinZoom = 2.0;
inline constexpr double kMaxZoom = 19.0;

double clampZoom(double zoom);
double clampLat(double lat);
double normalizeLon(double lon);
double worldSize(double zoom);
/** Web Mercator world position in the unit square at any zoom. */
ScreenPoint projectNormalized(double lat, double lon);
ScreenPoint project(double lat, double lon, double zoom);
GeoCoord unproject(const ScreenPoint &point, double zoom);
ScreenPoint toScreen(double lat, double lon, const GeoCoord &center, double zoom,
                     double widthPx, double heightPx);
GeoCoord pan(const GeoCoord &center, double dxPx, double dyPx, double zoom);
GeoCoord zoomAround(const GeoCoord &center, double oldZoom, double newZoom, double anchorX,
                    double anchorY, double widthPx, double heightPx);
QVector<MapTile> visibleTiles(const GeoCoord &center, double zoom, double widthPx, double heightPx);
QPair<ScreenPoint, double> tileRect(const MapTile &tile, const GeoCoord &center, double zoom,
                                    double widthPx, double heightPx);

} // namespace MapProjection
