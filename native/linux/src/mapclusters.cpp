#include "mapclusters.h"

#include <QHash>
#include <cmath>

namespace MapClusters {

QVector<MapCluster> build(const QVector<MapPhoto> &points, const GeoCoord &center, double zoom,
                          double widthPx, double heightPx, double radiusPx, double marginPx)
{
    QVector<MapCluster> clusters;
    if (points.isEmpty())
        return clusters;
    const double radius = std::max(1.0, radiusPx);
    const double radiusSq = radius * radius;
    const double z = MapProjection::clampZoom(zoom);
    const double world = MapProjection::worldSize(z);
    const ScreenPoint centerNorm = MapProjection::projectNormalized(center.lat, center.lon);
    const double halfWidth = widthPx / 2.0;
    const double halfHeight = heightPx / 2.0;
    QHash<quint64, QVector<int>> buckets;
    const auto cellKey = [](int cx, int cy) -> quint64 {
        return (quint64(quint32(cx)) << 32) | quint64(quint32(cy));
    };

    for (int index = 0; index < points.size(); ++index) {
        const MapPhoto &point = points[index];
        const ScreenPoint s{(point.normalized.x - centerNorm.x) * world + halfWidth,
                            (point.normalized.y - centerNorm.y) * world + halfHeight};
        if (s.x < -marginPx || s.x > widthPx + marginPx || s.y < -marginPx ||
            s.y > heightPx + marginPx) {
            continue;
        }
        const int cx = static_cast<int>(std::floor(s.x / radius));
        const int cy = static_cast<int>(std::floor(s.y / radius));
        int best = -1;
        double bestDist = radiusSq;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const auto it = buckets.constFind(cellKey(cx + dx, cy + dy));
                if (it == buckets.constEnd())
                    continue;
                for (int ci : it.value()) {
                    const ScreenPoint lead = clusters[ci].pos;
                    const double ddx = lead.x - s.x;
                    const double ddy = lead.y - s.y;
                    const double d2 = ddx * ddx + ddy * ddy;
                    if (d2 <= bestDist) {
                        bestDist = d2;
                        best = ci;
                    }
                }
            }
        }
        if (best >= 0) {
            clusters[best].memberIndices.push_back(index);
            continue;
        }
        MapCluster cluster;
        cluster.leaderIndex = index;
        cluster.memberIndices.push_back(index);
        cluster.pos = s;
        const int ci = clusters.size();
        clusters.push_back(cluster);
        buckets[cellKey(cx, cy)].push_back(ci);
    }
    return clusters;
}

} // namespace MapClusters
