#pragma once

#include "mapprojection.h"
#include "scanner.h"

#include <QVector>

/** One photo with a GPS point, for the map view. */
struct MapPhoto {
    PhotoItem photo;
    double lat = 0.0;
    double lon = 0.0;
    ScreenPoint normalized; ///< Precomputed Web Mercator position in the unit square.

    MapPhoto() = default;
    MapPhoto(const PhotoItem &item, double latitude, double longitude)
        : photo(item),
          lat(latitude),
          lon(longitude),
          normalized(MapProjection::projectNormalized(latitude, longitude))
    {
    }
};

/** Nearby photos that share one map marker. The first photo is the leader. */
struct MapCluster {
    int leaderIndex = -1;
    QVector<int> memberIndices;
    ScreenPoint pos;
    int count() const { return memberIndices.size(); }
};

/** Groups map photos by screen distance. A fixed pixel radius spreads clusters
 * into single thumbnails as the map zooms in. Photos at one spot stay grouped. */
namespace MapClusters {
inline constexpr double DefaultRadiusPx = 56.0;
inline constexpr double DefaultMarginPx = 64.0;

QVector<MapCluster> build(const QVector<MapPhoto> &points, const GeoCoord &center, double zoom,
                          double widthPx, double heightPx, double radiusPx = DefaultRadiusPx,
                          double marginPx = DefaultMarginPx);
} // namespace MapClusters
