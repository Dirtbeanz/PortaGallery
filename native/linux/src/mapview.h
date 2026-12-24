#pragma once

#include "mapclusters.h"
#include "mapprojection.h"
#include "scanner.h"

#include <QCache>
#include <QHash>
#include <QImage>
#include <QNetworkAccessManager>
#include <QPixmap>
#include <QPoint>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QVector>
#include <QWidget>

/** Online OpenStreetMap tile map with clustered photo thumbnails. */
class MapView : public QWidget {
    Q_OBJECT

public:
    explicit MapView(QWidget *parent = nullptr);

    void setPoints(const QVector<MapPhoto> &points);
    void appendPoints(const QVector<MapPhoto> &points);
    bool needsThumbnail(const PhotoItem &item) const;
    void setThumbnail(const PhotoItem &item, const QPixmap &pixmap);
    void markThumbnailFailed(const PhotoItem &item);

signals:
    void photoActivated(const QString &path);
    void visiblePhotosChanged(const QVector<PhotoItem> &photos);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    void requestTiles();
    void requestTile(const MapTile &tile);
    void scheduleVisibleRequest(const QVector<MapCluster> &clusters);
    void emitVisibleRequest();
    void invalidateClusters();
    QVector<MapCluster> clustersForCurrentView() const;
    void paintCluster(QPainter &painter, const MapCluster &cluster) const;
    bool activateMarker(const QPointF &pos);

    QNetworkAccessManager m_network;
    QVector<MapPhoto> m_points;
    quint64 m_pointsRevision = 0;
    mutable QVector<MapCluster> m_clusterCache;
    mutable bool m_clustersValid = false;
    mutable quint64 m_clusterPointsRevision = 0;
    mutable GeoCoord m_clusterCenter;
    mutable double m_clusterZoom = 0.0;
    mutable int m_clusterWidth = -1;
    mutable int m_clusterHeight = -1;
    GeoCoord m_center{20.0, 0.0};
    double m_zoom = 4.0;
    bool m_focused = false;
    QHash<MapTile, QImage> m_tiles;
    QSet<MapTile> m_requested;
    QPoint m_pressPos;
    QPoint m_lastPos;
    bool m_dragging = false;
    QCache<QString, QPixmap> m_thumbs;
    QSet<QString> m_failedThumbs;
    QTimer *m_requestTimer = nullptr;
    QStringList m_requestedKeys;
    QVector<PhotoItem> m_requestedPhotos;
};
