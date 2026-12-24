#include "mapview.h"

#include "theme.h"

#include <QMouseEvent>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QPainterPath>
#include <QUrl>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace {
constexpr int kTileSize = 256;
constexpr double kMarkerHit = 30.0;

QString thumbKey(const PhotoItem &item)
{
    return item.path + QLatin1Char('|') + QString::number(item.sizeBytes) + QLatin1Char('|') +
           QString::number(item.modifiedAtMs);
}
} // namespace

MapView::MapView(QWidget *parent)
    : QWidget(parent)
{
    setMinimumHeight(300);
    setCursor(Qt::OpenHandCursor);
    setAttribute(Qt::WA_OpaquePaintEvent);
    // 32768 units x 4 KB = 128 MB. Marker pixmaps are scaled to 100 px, so
    // each costs at most 9 units: all visible markers fit even on a 4K screen.
    m_thumbs.setMaxCost(32768);
    m_requestTimer = new QTimer(this);
    m_requestTimer->setSingleShot(true);
    m_requestTimer->setInterval(30);
    connect(m_requestTimer, &QTimer::timeout, this, &MapView::emitVisibleRequest);
}

void MapView::setPoints(const QVector<MapPhoto> &points)
{
    m_points = points;
    ++m_pointsRevision;
    invalidateClusters();
    m_thumbs.clear();
    m_failedThumbs.clear();
    m_requestedKeys.clear();
    m_requestedPhotos.clear();
    if (m_requestTimer)
        m_requestTimer->stop();
    if (points.isEmpty()) {
        m_focused = false;
    } else if (!m_focused) {
        m_center = {points.first().lat, points.first().lon};
        m_zoom = 6.0;
        m_focused = true;
    }
    if (!points.isEmpty() && isVisible())
        requestTiles();
    update();
}

void MapView::appendPoints(const QVector<MapPhoto> &points)
{
    if (points.isEmpty())
        return;
    m_points += points;
    ++m_pointsRevision;
    invalidateClusters();
    if (!m_focused) {
        m_center = {points.first().lat, points.first().lon};
        m_zoom = 6.0;
        m_focused = true;
    }
    if (isVisible())
        requestTiles();
    update();
}

bool MapView::needsThumbnail(const PhotoItem &item) const
{
    const QString key = thumbKey(item);
    return !m_thumbs.contains(key) && !m_failedThumbs.contains(key);
}

void MapView::setThumbnail(const PhotoItem &item, const QPixmap &pixmap)
{
    if (pixmap.isNull())
        return;
    const QString key = thumbKey(item);
    m_failedThumbs.remove(key);
    const QPixmap scaled = pixmap.scaled(100, 100, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    const QPixmap &stored = scaled.isNull() ? pixmap : scaled;
    const int cost = std::max(1, (stored.width() * stored.height() * 4) / 4096);
    m_thumbs.insert(key, new QPixmap(stored), cost);
    update();
}

void MapView::markThumbnailFailed(const PhotoItem &item)
{
    m_failedThumbs.insert(thumbKey(item));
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

void MapView::invalidateClusters()
{
    m_clustersValid = false;
    m_clusterCache.clear();
}

QVector<MapCluster> MapView::clustersForCurrentView() const
{
    if (m_points.isEmpty() || width() <= 0 || height() <= 0)
        return {};
    const int w = width();
    const int h = height();
    if (m_clustersValid && m_clusterPointsRevision == m_pointsRevision &&
        m_clusterWidth == w && m_clusterHeight == h && m_clusterZoom == m_zoom &&
        m_clusterCenter.lat == m_center.lat && m_clusterCenter.lon == m_center.lon) {
        return m_clusterCache;
    }
    m_clusterCache = MapClusters::build(m_points, m_center, m_zoom, w, h);
    m_clustersValid = true;
    m_clusterPointsRevision = m_pointsRevision;
    m_clusterWidth = w;
    m_clusterHeight = h;
    m_clusterZoom = m_zoom;
    m_clusterCenter = m_center;
    return m_clusterCache;
}

void MapView::scheduleVisibleRequest(const QVector<MapCluster> &clusters)
{
    QStringList keys;
    QVector<PhotoItem> photos;
    QSet<QString> seen;
    bool needsReload = false;
    for (const MapCluster &cluster : clusters) {
        if (cluster.leaderIndex < 0 || cluster.leaderIndex >= m_points.size())
            continue;
        const PhotoItem &photo = m_points[cluster.leaderIndex].photo;
        if (seen.contains(photo.path))
            continue;
        seen.insert(photo.path);
        keys << thumbKey(photo);
        photos.push_back(photo);
        if (needsThumbnail(photo))
            needsReload = true;
    }
    if (keys == m_requestedKeys && !needsReload)
        return;
    m_requestedKeys = keys;
    m_requestedPhotos = photos;
    if (m_requestTimer)
        m_requestTimer->start();
}

void MapView::emitVisibleRequest()
{
    emit visiblePhotosChanged(m_requestedPhotos);
}

void MapView::paintCluster(QPainter &painter, const MapCluster &cluster) const
{
    if (cluster.leaderIndex < 0 || cluster.leaderIndex >= m_points.size())
        return;
    const PhotoItem &photo = m_points[cluster.leaderIndex].photo;
    const Theme::Colors &c = Theme::colors();
    const bool stacked = cluster.count() > 1;
    const double side = stacked ? 50.0 : 42.0;
    const QRectF rect(cluster.pos.x - side / 2.0, cluster.pos.y - side / 2.0, side, side);
    const double radius = 10.0;

    if (stacked) {
        painter.setPen(QPen(c.border, 1.0));
        painter.setBrush(c.surface);
        painter.drawRoundedRect(rect.translated(3.0, 3.0), radius, radius);
    }

    QPainterPath clip;
    clip.addRoundedRect(rect, radius, radius);
    painter.save();
    painter.setClipPath(clip);
    painter.fillRect(rect, c.surfaceAlt);
    const QPixmap *pixmap = m_thumbs.object(thumbKey(photo));
    if (pixmap && !pixmap->isNull()) {
        const double scale =
            std::max(rect.width() / pixmap->width(), rect.height() / pixmap->height());
        const double targetWidth = pixmap->width() * scale;
        const double targetHeight = pixmap->height() * scale;
        painter.drawPixmap(
            QRectF(rect.center().x() - targetWidth / 2.0, rect.center().y() - targetHeight / 2.0,
                   targetWidth, targetHeight),
            *pixmap, QRectF(pixmap->rect()));
    } else {
        QFont font = painter.font();
        font.setPointSizeF(16.0);
        font.setWeight(QFont::DemiBold);
        painter.setFont(font);
        painter.setPen(c.accent);
        painter.drawText(rect, Qt::AlignCenter, QStringLiteral("▣"));
    }
    painter.restore();

    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(Qt::white, 2.5));
    painter.drawRoundedRect(rect.adjusted(1.25, 1.25, -1.25, -1.25), radius - 1.0,
                            radius - 1.0);

    if (stacked) {
        const QString label =
            cluster.count() > 999 ? QStringLiteral("999+") : QString::number(cluster.count());
        QFont font = painter.font();
        font.setPointSizeF(8.5);
        font.setWeight(QFont::Bold);
        painter.setFont(font);
        const int textWidth = painter.fontMetrics().horizontalAdvance(label);
        const double badgeRadius = std::max(10.0, textWidth / 2.0 + 6.0);
        const QPointF center(rect.right() - 3.0, rect.top() + 3.0);
        painter.setPen(QPen(Qt::white, 2.0));
        painter.setBrush(c.accent);
        painter.drawEllipse(center, badgeRadius, badgeRadius);
        painter.setPen(c.accentText);
        painter.drawText(QRectF(center.x() - badgeRadius, center.y() - badgeRadius,
                                badgeRadius * 2.0, badgeRadius * 2.0),
                         Qt::AlignCenter, label);
    }
}

void MapView::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.fillRect(rect(), Theme::isDark() ? QColor(0x16, 0x1a, 0x20) : QColor(0xe9, 0xec, 0xf1));
    const double w = width();
    const double h = height();
    requestTiles();
    const QVector<MapCluster> clusters = clustersForCurrentView();
    scheduleVisibleRequest(clusters);

    const QVector<MapTile> tiles = MapProjection::visibleTiles(m_center, m_zoom, w, h);
    for (const MapTile &tile : tiles) {
        const auto it = m_tiles.constFind(tile);
        if (it == m_tiles.constEnd())
            continue;
        const auto rect = MapProjection::tileRect(tile, m_center, m_zoom, w, h);
        painter.drawImage(QRectF(rect.first.x, rect.first.y, rect.second, rect.second), *it);
    }

    painter.setRenderHint(QPainter::Antialiasing);
    for (int i = clusters.size() - 1; i >= 0; --i) {
        if (clusters[i].count() > 1)
            paintCluster(painter, clusters[i]);
    }
    for (const MapCluster &cluster : clusters) {
        if (cluster.count() == 1)
            paintCluster(painter, cluster);
    }
}

bool MapView::activateMarker(const QPointF &pos)
{
    const QVector<MapCluster> clusters = clustersForCurrentView();
    for (int i = clusters.size() - 1; i >= 0; --i) {
        const MapCluster &cluster = clusters[i];
        if (cluster.leaderIndex < 0 || cluster.leaderIndex >= m_points.size())
            continue;
        const double dx = cluster.pos.x - pos.x();
        const double dy = cluster.pos.y - pos.y();
        if (dx * dx + dy * dy > kMarkerHit * kMarkerHit)
            continue;
        const MapPhoto &lead = m_points[cluster.leaderIndex];
        if (cluster.count() > 1 && m_zoom < MapProjection::kMaxZoom - 1.0) {
            m_center = {lead.lat, lead.lon};
            m_zoom = MapProjection::clampZoom(m_zoom + 2.0);
            update();
            return true;
        }
        emit photoActivated(lead.photo.path);
        return true;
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
