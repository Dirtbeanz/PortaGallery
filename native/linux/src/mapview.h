#pragma once

#include "mapprojection.h"
#include "scanner.h"

#include <QHash>
#include <QImage>
#include <QNetworkAccessManager>
#include <QPoint>
#include <QSet>
#include <QVector>
#include <QWidget>

struct MapPhoto {
    PhotoItem photo;
    double lat = 0.0;
    double lon = 0.0;
};

/** Online OpenStreetMap tile map with photo markers. */
class MapView : public QWidget {
    Q_OBJECT

public:
    explicit MapView(QWidget *parent = nullptr);

    void setPoints(const QVector<MapPhoto> &points);

signals:
    void photoActivated(const QString &path);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    void requestTiles();
    void requestTile(const MapTile &tile);
    bool activateMarker(const QPointF &pos);

    QNetworkAccessManager m_network;
    QVector<MapPhoto> m_points;
    GeoCoord m_center{20.0, 0.0};
    double m_zoom = 4.0;
    bool m_focused = false;
    QHash<MapTile, QImage> m_tiles;
    QSet<MapTile> m_requested;
    QPoint m_pressPos;
    QPoint m_lastPos;
    bool m_dragging = false;
};
