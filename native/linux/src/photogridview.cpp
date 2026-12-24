#include "photogridview.h"

#include "theme.h"

#include <QCache>
#include <QColor>
#include <QEvent>
#include <QFont>
#include <QHash>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QResizeEvent>
#include <QScrollBar>
#include <QSet>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolTip>
#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

namespace {

/** Memory cache key: exact file identity, independent of the 32-bit disk hash. */
QString thumbMemoryKey(const PhotoItem &item)
{
    return item.path + QLatin1Char('|') + QString::number(item.sizeBytes) + QLatin1Char('|') +
           QString::number(item.modifiedAtMs);
}

/** Cache key with the zoom-based pixel bucket, so small tiles use small pixmaps. */
QString thumbCacheKey(const PhotoItem &item, int bucket)
{
    return thumbMemoryKey(item) + QLatin1Char('|') + QString::number(bucket);
}

} // namespace

class GridCanvas : public QWidget {
public:
    GridCanvas(std::function<void()> onSelectionChanged,
               std::function<void(int)> onPhotoActivated,
               std::function<void()> onTrashRequested, QWidget *parent)
        : QWidget(parent),
          m_onSelectionChanged(std::move(onSelectionChanged)),
          m_onPhotoActivated(std::move(onPhotoActivated)),
          m_onTrashRequested(std::move(onTrashRequested))
    {
        setFocusPolicy(Qt::StrongFocus);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setMinimumHeight(0);
        // 32768 units x 4 KB = 128 MB of decoded thumbnails.
        m_thumbCache.setMaxCost(32768);
    }

    void setContent(const QVector<DateSection> &sections,
                    const QMap<QString, int> &rotationOverrides, int zoomLevel)
    {
        if (zoomLevel >= 0)
            m_zoomLevel = ZoomLevels::clamp(zoomLevel);
        m_sections = sections;
        m_rotations.clear();
        for (auto it = rotationOverrides.cbegin(); it != rotationOverrides.cend(); ++it)
            m_rotations.insert(it.key(), it.value());
        m_photos.clear();
        m_indexByPath.clear();
        for (const DateSection &section : m_sections) {
            for (const PhotoItem &photo : section.photos) {
                m_indexByPath.insert(photo.path, m_photos.size());
                m_photos.push_back(photo);
            }
        }
        m_selected.clear();
        m_anchorIndex = -1;
        m_activeSection = -1;
        rebuildLayout();
        m_onSelectionChanged();
    }

    int zoomLevel() const { return m_zoomLevel; }

    void setZoomLevel(int level)
    {
        const int clamped = ZoomLevels::clamp(level);
        if (clamped == m_zoomLevel)
            return;
        m_zoomLevel = clamped;
        rebuildLayout();
    }

    void setThumbnail(const PhotoItem &item, const QPixmap &pixmap)
    {
        if (pixmap.isNull())
            return;
        m_failedThumbs.remove(thumbMemoryKey(item));
        const int bucket = cacheBucket();
        QPixmap stored = pixmap;
        if (bucket > 0 && (stored.width() > bucket || stored.height() > bucket)) {
            stored = stored.scaled(bucket, bucket, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
        const int cost = std::max(1, (stored.width() * stored.height() * 4) / 4096);
        m_thumbCache.insert(thumbCacheKey(item, bucket), new QPixmap(stored), cost);
        if (m_indexByPath.contains(item.path))
            update();
    }

    bool needsThumbnail(const PhotoItem &item) const
    {
        const QString key = thumbCacheKey(item, cacheBucket());
        return !m_thumbCache.contains(key) &&
               !m_failedThumbs.contains(thumbMemoryKey(item));
    }

    void markThumbnailFailed(const PhotoItem &item)
    {
        m_failedThumbs.insert(thumbMemoryKey(item));
    }

    void clearThumbnailState()
    {
        m_thumbCache.clear();
        m_failedThumbs.clear();
        update();
    }

    void setActiveSection(int section)
    {
        if (m_activeSection == section)
            return;
        m_activeSection = section;
        update();
    }

    quint64 layoutVersion() const { return m_layoutVersion; }

    std::optional<ZoomAnchor> captureAnchor(double scrollOffset) const
    {
        return GridAnchor::capture(m_layout, m_sections, scrollOffset);
    }

    std::optional<double> restoreOffset(const ZoomAnchor &anchor) const
    {
        return GridAnchor::restoreOffset(m_layout, m_sections, anchor);
    }

    VisibleItemsPlanner::EntryRange visibleRange(double scrollOffset, double viewportHeight,
                                                 double margin) const
    {
        return VisibleItemsPlanner::visibleEntryRange(m_layout, scrollOffset, viewportHeight, margin);
    }

    QVector<PhotoItem> photosForRange(const VisibleItemsPlanner::EntryRange &range) const
    {
        return VisibleItemsPlanner::photosForEntries(m_layout, range.first, range.last);
    }

    int activeSection(double scrollOffset, double viewportHeight) const
    {
        return DateIndicator::activeSectionIndex(m_layout, scrollOffset, viewportHeight);
    }

    QString activeLabel(double scrollOffset, double viewportHeight) const
    {
        return DateIndicator::activeLabel(m_layout, m_sections, scrollOffset, viewportHeight);
    }

    QStringList selectedPaths() const
    {
        QStringList paths;
        for (int i = 0; i < m_photos.size(); i++) {
            if (m_selected.contains(i))
                paths << m_photos[i].path;
        }
        return paths;
    }

    int selectedCount() const { return m_selected.size(); }

    void selectAll()
    {
        m_selected.clear();
        for (int i = 0; i < m_photos.size(); i++)
            m_selected.insert(i);
        m_anchorIndex = m_photos.isEmpty() ? -1 : 0;
        m_onSelectionChanged();
        update();
    }

    void clearSelection()
    {
        if (m_selected.isEmpty() && m_anchorIndex < 0)
            return;
        m_selected.clear();
        m_anchorIndex = -1;
        m_onSelectionChanged();
        update();
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        QPainter painter(this);
        const Theme::Colors &colors = Theme::colors();
        painter.fillRect(event->rect(), colors.window);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        const QRectF clip(event->rect());
        if (m_layout.entries.isEmpty())
            return;
        int index = Timeline::lastIndexAtOrBefore(m_layout, clip.top());
        if (index < 0)
            return;
        for (; index < m_layout.entries.size(); ++index) {
            const TimelineEntry &entry = m_layout.entries[index];
            if (entry.start > clip.bottom())
                break;
            if (entry.start + entry.height < clip.top())
                continue;
            if (entry.isHeader()) {
                if (entry.sectionIndex < 0 || entry.sectionIndex >= m_sections.size())
                    continue;
                QFont font = painter.font();
                font.setPointSizeF(std::max(9.0, font.pointSizeF() * 0.95));
                font.setWeight(QFont::DemiBold);
                painter.setFont(font);
                painter.setPen(entry.sectionIndex == m_activeSection ? colors.accent : colors.text);
                const double inset = JustifiedLayout::HPadding + 10.0;
                const QRectF labelRect(inset, entry.start, std::max(0.0, m_layout.width - 2.0 * inset),
                                       entry.height);
                painter.drawText(labelRect, Qt::AlignLeft | Qt::AlignVCenter,
                                 m_sections[entry.sectionIndex].header);
                continue;
            }
            if (entry.sectionIndex < 0 || entry.sectionIndex >= m_layout.rowsBySection.size())
                continue;
            const QVector<GridRow> &rows = m_layout.rowsBySection[entry.sectionIndex];
            if (entry.rowIndex < 0 || entry.rowIndex >= rows.size())
                continue;
            const GridRow &row = rows[entry.rowIndex];
            double x = JustifiedLayout::HPadding;
            for (const GridItem &item : row.items) {
                paintTile(painter, QRectF(x, entry.start, item.width, row.height), item.photo);
                x += item.width + JustifiedLayout::Spacing;
            }
        }
    }

    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        const double width = std::max(1, event->size().width());
        if (m_layout.width != width ||
            m_layout.rowHeight != ZoomLevels::rowHeight(m_zoomLevel, width)) {
            rebuildLayout();
        }
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        setFocus(Qt::MouseFocusReason);
        if (event->button() != Qt::LeftButton) {
            QWidget::mousePressEvent(event);
            return;
        }
        const int index = indexAt(event->position());
        const Qt::KeyboardModifiers modifiers = event->modifiers();
        if (index < 0) {
            if (!m_selected.isEmpty() && !(modifiers & Qt::ControlModifier)) {
                m_selected.clear();
                m_anchorIndex = -1;
                m_onSelectionChanged();
                update();
            }
            return;
        }
        if ((modifiers & Qt::ShiftModifier) && m_anchorIndex >= 0) {
            if (!(modifiers & Qt::ControlModifier))
                m_selected.clear();
            const int from = std::min(m_anchorIndex, index);
            const int to = std::max(m_anchorIndex, index);
            for (int i = from; i <= to; i++)
                m_selected.insert(i);
        } else if (modifiers & Qt::ControlModifier) {
            if (m_selected.contains(index))
                m_selected.remove(index);
            else
                m_selected.insert(index);
            m_anchorIndex = index;
        } else {
            m_selected.clear();
            m_selected.insert(index);
            m_anchorIndex = index;
        }
        m_onSelectionChanged();
        update();
    }

    void mouseDoubleClickEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            const int index = indexAt(event->position());
            if (index >= 0) {
                m_onPhotoActivated(index);
                return;
            }
        }
        QWidget::mouseDoubleClickEvent(event);
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->matches(QKeySequence::SelectAll)) {
            selectAll();
            return;
        }
        // Escape bubbles to MainWindow so search closes before selection clears.
        if (event->key() == Qt::Key_Delete && !m_selected.isEmpty()) {
            if (m_onTrashRequested)
                m_onTrashRequested();
            return;
        }
        QWidget::keyPressEvent(event);
    }

    bool event(QEvent *event) override
    {
        if (event->type() == QEvent::ToolTip) {
            auto *help = static_cast<QHelpEvent *>(event);
            const int index = indexAt(help->pos());
            if (index >= 0) {
                const PhotoItem &item = m_photos[index];
                QToolTip::showText(help->globalPos(),
                                   item.isVideo
                                       ? QStringLiteral("Video · %1").arg(item.path)
                                       : item.path,
                                   this);
            } else {
                QToolTip::hideText();
            }
            return true;
        }
        return QWidget::event(event);
    }

private:
    void rebuildLayout()
    {
        const double width = std::max(1, this->width());
        const double rowHeight = ZoomLevels::rowHeight(m_zoomLevel, width);
        m_layout = JustifiedLayout::build(
            m_sections, width, rowHeight, [this](const PhotoItem &photo) {
                return displayAspectRatio(photo.aspectRatio, m_rotations.value(photo.path, 0));
            });
        ++m_layoutVersion;
        const int contentHeight = static_cast<int>(std::ceil(m_layout.totalHeight));
        if (minimumHeight() != contentHeight)
            setMinimumHeight(contentHeight);
        update();
    }

    int indexAt(const QPointF &pos) const
    {
        if (m_layout.entries.isEmpty())
            return -1;
        const int entryIndex = Timeline::lastIndexAtOrBefore(m_layout, pos.y());
        if (entryIndex < 0 || entryIndex >= m_layout.entries.size())
            return -1;
        const TimelineEntry &entry = m_layout.entries[entryIndex];
        if (pos.y() < entry.start || pos.y() >= entry.start + entry.height)
            return -1;
        if (entry.isHeader())
            return -1;
        if (entry.sectionIndex < 0 || entry.sectionIndex >= m_layout.rowsBySection.size())
            return -1;
        const QVector<GridRow> &rows = m_layout.rowsBySection[entry.sectionIndex];
        if (entry.rowIndex < 0 || entry.rowIndex >= rows.size())
            return -1;
        const GridRow &row = rows[entry.rowIndex];
        if (pos.y() >= entry.start + row.height)
            return -1;
        double x = JustifiedLayout::HPadding;
        for (const GridItem &item : row.items) {
            if (pos.x() >= x && pos.x() < x + item.width)
                return m_indexByPath.value(item.photo.path, -1);
            x += item.width + JustifiedLayout::Spacing;
        }
        return -1;
    }

    void paintTile(QPainter &painter, const QRectF &cell, const PhotoItem &photo)
    {
        const Theme::Colors &c = Theme::colors();
        const QRectF rect = cell.adjusted(1.0, 1.0, -1.0, -1.0);
        if (rect.width() <= 0.0 || rect.height() <= 0.0)
            return;
        const double radius = std::min(10.0, std::min(rect.width(), rect.height()) / 2.0);
        QPainterPath clipPath;
        clipPath.addRoundedRect(rect, radius, radius);
        painter.save();
        painter.setClipPath(clipPath);
        painter.fillRect(rect, c.surfaceAlt);
        const QPixmap *pixmap = m_thumbCache.object(thumbCacheKey(photo, cacheBucket()));
        if (pixmap && !pixmap->isNull()) {
            const int turns = ((m_rotations.value(photo.path, 0) % 4) + 4) % 4;
            const double rectWidth = turns % 2 == 0 ? rect.width() : rect.height();
            const double rectHeight = turns % 2 == 0 ? rect.height() : rect.width();
            const double scale =
                std::max(rectWidth / pixmap->width(), rectHeight / pixmap->height());
            const double targetWidth = pixmap->width() * scale;
            const double targetHeight = pixmap->height() * scale;
            painter.save();
            painter.translate(rect.center());
            if (turns != 0)
                painter.rotate(turns * 90.0);
            painter.drawPixmap(QRectF(-targetWidth / 2.0, -targetHeight / 2.0, targetWidth,
                                      targetHeight),
                               *pixmap, QRectF(pixmap->rect()));
            painter.restore();
        }
        if (photo.isVideo) {
            const QRectF badge(rect.left() + 7.0, rect.bottom() - 23.0, 26.0, 16.0);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(0, 0, 0, 155));
            painter.drawRoundedRect(badge, 5.0, 5.0);
            QFont font = painter.font();
            font.setPointSizeF(8.0);
            font.setWeight(QFont::DemiBold);
            painter.setFont(font);
            painter.setPen(Qt::white);
            painter.drawText(badge, Qt::AlignCenter, QStringLiteral("▶"));
        }
        painter.restore();
        const int index = m_indexByPath.value(photo.path, -1);
        if (m_selected.contains(index)) {
            QPainterPath outlinePath;
            outlinePath.addRoundedRect(rect.adjusted(1.5, 1.5, -1.5, -1.5),
                                       std::max(0.0, radius - 1.5), std::max(0.0, radius - 1.5));
            painter.setPen(QPen(c.accent, 3.0));
            painter.setBrush(Qt::NoBrush);
            painter.drawPath(outlinePath);
        }
    }

    /** Small tiles keep pixmaps at about 2x row height, so the 128 MB cache
     *  holds every tile on screen at the widest zoom level. */
    int cacheBucket() const
    {
        if (m_layout.rowHeight <= 0.0)
            return 0;
        return std::clamp(int(std::ceil(m_layout.rowHeight * 2.0)), 1, 320);
    }

    std::function<void()> m_onSelectionChanged;
    std::function<void(int)> m_onPhotoActivated;
    std::function<void()> m_onTrashRequested;
    QVector<PhotoItem> m_photos;
    QHash<QString, int> m_indexByPath;
    QVector<DateSection> m_sections;
    QHash<QString, int> m_rotations;
    QCache<QString, QPixmap> m_thumbCache;
    QSet<QString> m_failedThumbs;
    GridLayout m_layout;
    int m_zoomLevel = ZoomLevels::Default;
    QSet<int> m_selected;
    int m_anchorIndex = -1;
    int m_activeSection = -1;
    quint64 m_layoutVersion = 0;
};

PhotoGridWidget::PhotoGridWidget(QWidget *parent) : QScrollArea(parent)
{
    setFrameShape(QFrame::NoFrame);
    setWidgetResizable(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_canvas = new GridCanvas([this] { emit selectionChanged(); },
                              [this](int index) { emit photoActivated(index); },
                              [this] { emit trashRequested(); }, this);
    setWidget(m_canvas);

    m_indicator = new QLabel(viewport());
    m_indicator->setObjectName(QStringLiteral("dateIndicator"));
    m_indicator->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_indicator->setAlignment(Qt::AlignCenter);
    m_indicator->setContentsMargins(14, 7, 14, 7);
    m_indicator->hide();
    updateIndicatorStyle();

    m_indicatorTimer = new QTimer(this);
    m_indicatorTimer->setSingleShot(true);
    m_indicatorTimer->setInterval(900);
    connect(m_indicatorTimer, &QTimer::timeout, this, &PhotoGridWidget::hideIndicator);

    m_visibleTimer = new QTimer(this);
    m_visibleTimer->setSingleShot(true);
    m_visibleTimer->setInterval(30);
    connect(m_visibleTimer, &QTimer::timeout, this, &PhotoGridWidget::updateVisiblePhotos);

    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, &PhotoGridWidget::onScroll);
    viewport()->installEventFilter(this);
}

PhotoGridWidget::~PhotoGridWidget() = default;

bool PhotoGridWidget::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == viewport() && event->type() == QEvent::Resize) {
        positionIndicator();
        scheduleVisibleUpdate();
    }
    return QScrollArea::eventFilter(watched, event);
}

void PhotoGridWidget::setContent(const QVector<DateSection> &sections,
                                 const QMap<QString, int> &rotationOverrides,
                                 const std::optional<ZoomAnchor> &anchor, int zoomLevel)
{
    hideIndicator();
    m_indicatorTimer->stop();
    m_visibleTimer->stop();
    const quint64 token = ++m_scrollToken;
    m_suppressScroll = true;
    {
        const QSignalBlocker blocker(verticalScrollBar());
        verticalScrollBar()->setValue(0);
    }
    m_canvas->setContent(sections, rotationOverrides, zoomLevel);
    m_layoutVersionSeen = 0;
    m_lastFirstEntry = -2;
    m_lastLastEntry = -2;
    if (anchor) {
        restoreAnchor(*anchor, token);
    } else {
        m_suppressScroll = false;
        updateVisiblePhotos();
    }
}

void PhotoGridWidget::clear()
{
    setContent({}, {}, std::nullopt, -1);
}

int PhotoGridWidget::zoomLevel() const
{
    return m_canvas ? m_canvas->zoomLevel() : ZoomLevels::Default;
}

void PhotoGridWidget::setZoomLevel(int level)
{
    if (!m_canvas)
        return;
    const int clamped = ZoomLevels::clamp(level);
    if (m_canvas->zoomLevel() == clamped)
        return;
    hideIndicator();
    m_indicatorTimer->stop();
    m_visibleTimer->stop();
    const auto anchor = captureAnchor();
    const quint64 token = ++m_scrollToken;
    m_suppressScroll = true;
    m_canvas->setZoomLevel(clamped);
    m_layoutVersionSeen = 0;
    m_lastFirstEntry = -2;
    m_lastLastEntry = -2;
    if (anchor) {
        restoreAnchor(*anchor, token);
    } else {
        m_suppressScroll = false;
        updateVisiblePhotos();
    }
}

std::optional<ZoomAnchor> PhotoGridWidget::captureAnchor() const
{
    return m_canvas ? m_canvas->captureAnchor(verticalScrollBar()->value()) : std::nullopt;
}

void PhotoGridWidget::setThumbnail(const PhotoItem &item, const QPixmap &pixmap)
{
    if (m_canvas)
        m_canvas->setThumbnail(item, pixmap);
}

bool PhotoGridWidget::needsThumbnail(const PhotoItem &item) const
{
    return m_canvas && m_canvas->needsThumbnail(item);
}

void PhotoGridWidget::markThumbnailFailed(const PhotoItem &item)
{
    if (m_canvas)
        m_canvas->markThumbnailFailed(item);
}

void PhotoGridWidget::clearThumbnailState()
{
    if (m_canvas)
        m_canvas->clearThumbnailState();
}

void PhotoGridWidget::onScroll(int value)
{
    if (m_suppressScroll)
        return;
    updateIndicator(value);
    scheduleVisibleUpdate();
}

void PhotoGridWidget::updateIndicator(int scrollValue)
{
    const int section = m_canvas->activeSection(scrollValue, viewportHeight());
    const QString label = m_canvas->activeLabel(scrollValue, viewportHeight());
    if (section < 0 || label.isEmpty()) {
        hideIndicator();
        return;
    }
    m_activeSection = section;
    m_canvas->setActiveSection(section);
    if (m_indicator->text() != label)
        m_indicator->setText(label);
    m_indicator->adjustSize();
    positionIndicator();
    m_indicator->show();
    m_indicator->raise();
    m_indicatorTimer->start(900);
}

void PhotoGridWidget::hideIndicator()
{
    if (m_indicator)
        m_indicator->hide();
    if (m_activeSection != -1) {
        m_activeSection = -1;
        if (m_canvas)
            m_canvas->setActiveSection(-1);
    }
}

void PhotoGridWidget::updateIndicatorStyle()
{
    if (!m_indicator)
        return;
    const Theme::Colors &c = Theme::colors();
    m_indicator->setStyleSheet(
        QStringLiteral("QLabel#dateIndicator { background-color: %1; color: %2; border-radius: 14px; "
                       "font-weight: 600; font-size: 13px; }")
            .arg(c.accent.name(), c.accentText.name()));
}

void PhotoGridWidget::positionIndicator()
{
    if (!m_indicator || !viewport())
        return;
    m_indicator->adjustSize();
    const int x = (viewport()->width() - m_indicator->width()) / 2;
    m_indicator->move(std::max(0, x), 8);
}

int PhotoGridWidget::viewportHeight() const
{
    return viewport() ? viewport()->height() : height();
}

void PhotoGridWidget::scheduleVisibleUpdate()
{
    if (m_visibleTimer && !m_suppressScroll)
        m_visibleTimer->start();
}

void PhotoGridWidget::updateVisiblePhotos()
{
    if (!m_canvas || m_suppressScroll)
        return;
    const double offset = verticalScrollBar()->value();
    const VisibleItemsPlanner::EntryRange range =
        m_canvas->visibleRange(offset, viewportHeight(), 180.0);
    if (!range.isValid()) {
        m_layoutVersionSeen = m_canvas->layoutVersion();
        m_lastFirstEntry = -2;
        m_lastLastEntry = -2;
        return;
    }
    const quint64 version = m_canvas->layoutVersion();
    if (version == m_layoutVersionSeen && range.first == m_lastFirstEntry &&
        range.last == m_lastLastEntry) {
        return;
    }
    m_layoutVersionSeen = version;
    m_lastFirstEntry = range.first;
    m_lastLastEntry = range.last;
    emit visiblePhotosChanged(m_canvas->photosForRange(range));
}

void PhotoGridWidget::restoreAnchor(const ZoomAnchor &anchor, quint64 token)
{
    const auto offset = m_canvas->restoreOffset(anchor);
    if (!offset) {
        if (token == m_scrollToken) {
            m_suppressScroll = false;
            updateVisiblePhotos();
        }
        return;
    }
    restoreOffsetWithRetry(*offset, 5, token);
}

void PhotoGridWidget::restoreOffsetWithRetry(double target, int attempts, quint64 token)
{
    if (token != m_scrollToken)
        return;
    QTimer::singleShot(0, this, [this, target, attempts, token] {
        if (token != m_scrollToken)
            return;
        QScrollBar *bar = verticalScrollBar();
        const int maxValue = std::max(0, bar->maximum());
        const int value = std::clamp(qRound(target), 0, maxValue);
        {
            QSignalBlocker blocker(bar);
            bar->setValue(value);
        }
        if (target > maxValue + 1 && attempts > 0) {
            restoreOffsetWithRetry(target, attempts - 1, token);
            return;
        }
        m_suppressScroll = false;
        m_layoutVersionSeen = 0;
        m_lastFirstEntry = -2;
        m_lastLastEntry = -2;
        updateVisiblePhotos();
    });
}

void PhotoGridWidget::refreshTheme()
{
    updateIndicatorStyle();
    positionIndicator();
    if (m_canvas)
        m_canvas->update();
}

QStringList PhotoGridWidget::selectedPaths() const
{
    return m_canvas ? m_canvas->selectedPaths() : QStringList();
}

int PhotoGridWidget::selectedCount() const
{
    return m_canvas ? m_canvas->selectedCount() : 0;
}

void PhotoGridWidget::selectAll()
{
    if (m_canvas)
        m_canvas->selectAll();
}

void PhotoGridWidget::clearSelection()
{
    if (m_canvas)
        m_canvas->clearSelection();
}

void PhotoGridWidget::focusGrid()
{
    if (m_canvas)
        m_canvas->setFocus(Qt::OtherFocusReason);
}
