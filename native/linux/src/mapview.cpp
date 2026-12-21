#include "mapview.h"

#include "theme.h"

#include <QMouseEvent>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QUrl>
#include <QWheelEvent>
#include <cmath>

namespace {
constexpr int kTileSize = 256;
constexpr double kMarkerRadius = 8.0;
constexpr double kMarkerHit = 16.0;
}

MapView::MapView(QWidget *parent)
    : QWidget(parent)
{
    setMinimumHeight(300);
    setCursor(Qt::OpenHandCursor);
    setAttribute(Qt::WA_OpaquePaintEvent);
}

void MapView::setPoints(const QVector<MapPhoto> &points)
{
    m_points = points;
    if (points.isEmpty()) {
        m_focused = false;
    } else if (!m_focused) {
        m_center = {points.first().lat, points.first().lon};
        m_zoom = 6.0;
        m_focused = true;
    }
    if (!points.isEmpty())
        requestTiles();
    update();
}

void MapView::requestTile(const MapTile &tile)
{
    if (m_requested.contains(tile))
        return;
    m_requested.insert(tile);
    const QUrl url(QStringLiteral("https://tile.openstreetmap.org/%1/%2/%3.png")
                       .arg(tile.zoom)
                       .arg(tile.x)
                       .arg(tile.y));
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", "PortaGallery/2.0 (com.photoalbum.photo_gallery)");
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, tile, reply] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            m_requested.remove(tile);
            return;
        }
        QImage image;
        if (image.loadFromData(reply->readAll())) {
            m_tiles.insert(tile, image);
            update();
        } else {
            m_requested.remove(tile);
        }
    });
}

void MapView::requestTiles()
{
    if (width() <= 0 || height() <= 0)
        return;
    const QVector<MapTile> tiles = MapProjection::visibleTiles(
        m_center, m_zoom, width(), height());
    for (const MapTile &tile : tiles)
        requestTile(tile);
}

void MapView::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.fillRect(rect(), Theme::isDark() ? QColor(0x16, 0x1a, 0x20) : QColor(0xe9, 0xec, 0xf1));
    const double w = width();
    const double h = height();
    requestTiles();

    const QVector<MapTile> tiles = MapProjection::visibleTiles(m_center, m_zoom, w, h);
    for (const MapTile &tile : tiles) {
        const auto it = m_tiles.constFind(tile);
        if (it == m_tiles.constEnd())
            continue;
        const auto rect = MapProjection::tileRect(tile, m_center, m_zoom, w, h);
        painter.drawImage(QRectF(rect.first.x, rect.first.y, rect.second, rect.second), *it);
    }

    painter.setRenderHint(QPainter::Antialiasing);
    for (const MapPhoto &point : m_points) {
        const ScreenPoint s = MapProjection::toScreen(
            point.lat, point.lon, m_center, m_zoom, w, h);
        if (s.x < -48.0 || s.x > w + 48.0 || s.y < -48.0 || s.y > h + 48.0)
            continue;
        painter.setPen(QPen(Qt::white, 2.0));
        painter.setBrush(Theme::colors().accent);
        painter.drawEllipse(QPointF(s.x, s.y), kMarkerRadius, kMarkerRadius);
    }
}

bool MapView::activateMarker(const QPointF &pos)
{
    const double w = width();
    const double h = height();
    for (int i = m_points.size() - 1; i >= 0; i--) {
        const MapPhoto &point = m_points[i];
        const ScreenPoint s = MapProjection::toScreen(
            point.lat, point.lon, m_center, m_zoom, w, h);
        const double dx = s.x - pos.x();
        const double dy = s.y - pos.y();
        if (dx * dx + dy * dy <= kMarkerHit * kMarkerHit) {
            emit photoActivated(point.photo.path);
            return true;
        }
    }
    return false;
}

void MapView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_pressPos = event->pos();
        m_lastPos = event->pos();
        m_dragging = false;
    }
}

void MapView::mouseMoveEvent(QMouseEvent *event)
{
    if (!(event->buttons() & Qt::LeftButton))
        return;
    const QPoint delta = event->pos() - m_lastPos;
    m_lastPos = event->pos();
    if ((event->pos() - m_pressPos).manhattanLength() > 4) {
        m_dragging = true;
        setCursor(Qt::ClosedHandCursor);
    }
    if (m_dragging) {
        m_center = MapProjection::pan(m_center, delta.x(), delta.y(), m_zoom);
        update();
    }
}

void MapView::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    setCursor(Qt::OpenHandCursor);
    if (m_dragging) {
        m_dragging = false;
        return;
    }
    activateMarker(event->position());
}

void MapView::wheelEvent(QWheelEvent *event)
{
    if (event->angleDelta().y() == 0) {
        event->ignore();
        return;
    }
    const double factor = event->angleDelta().y() > 0 ? 1.2 : 1.0 / 1.2;
    const double newZoom = MapProjection::clampZoom(m_zoom * factor);
    if (newZoom == m_zoom) {
        event->accept();
        return;
    }
    const QPointF anchor = event->position();
    m_center = MapProjection::zoomAround(m_center, m_zoom, newZoom,
                                         anchor.x(), anchor.y(), width(), height());
    m_zoom = newZoom;
    update();
    event->accept();
}
