#include "photogridview.h"

#include "theme.h"

#include <QColor>
#include <QEvent>
#include <QFont>
#include <QHash>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QResizeEvent>
#include <QScrollBar>
#include <QSet>
#include <QToolTip>
#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

class GridCanvas : public QWidget {
public:
    GridCanvas(std::function<void()> onSelectionChanged,
               std::function<void(int)> onPhotoActivated, QWidget *parent)
        : QWidget(parent),
          m_onSelectionChanged(std::move(onSelectionChanged)),
          m_onPhotoActivated(std::move(onPhotoActivated))
    {
        setFocusPolicy(Qt::StrongFocus);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setMinimumHeight(0);
    }

    void setContent(const QVector<DateSection> &sections,
                    const QMap<QString, int> &rotationOverrides)
    {
        m_sections = sections;
        m_rotations = rotationOverrides;
        m_photos.clear();
        m_indexByPath.clear();
        for (const DateSection &section : m_sections) {
            for (const PhotoItem &photo : section.photos) {
                m_indexByPath.insert(photo.path, m_photos.size());
                m_photos.push_back(photo);
            }
        }
        m_thumbnails.clear();
        m_selected.clear();
        m_anchorIndex = -1;
        rebuildLayout();
        m_onSelectionChanged();
    }

    void setZoomLevel(int level)
    {
        const int clamped = ZoomLevels::clamp(level);
        if (clamped == m_zoomLevel)
            return;
        m_zoomLevel = clamped;
        rebuildLayout();
    }

    void setThumbnail(const QString &path, const QPixmap &pixmap)
    {
        m_thumbnails.insert(path, pixmap);
        update();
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

protected:
    void paintEvent(QPaintEvent *event) override
    {
        QPainter painter(this);
        painter.fillRect(event->rect(), Theme::colors().window);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        const QRectF clip(event->rect());
        for (const TimelineEntry &entry : m_layout.entries) {
            if (entry.start + entry.height < clip.top())
                continue;
            if (entry.start > clip.bottom())
                break;
            if (entry.isHeader()) {
                if (entry.sectionIndex < 0 || entry.sectionIndex >= m_sections.size())
                    continue;
                QFont font = painter.font();
                font.setPointSizeF(std::max(9.0, font.pointSizeF() * 0.95));
                font.setWeight(QFont::DemiBold);
                painter.setFont(font);
                painter.setPen(Theme::colors().text);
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
            m_selected.clear();
            for (int i = 0; i < m_photos.size(); i++)
                m_selected.insert(i);
            m_anchorIndex = m_photos.isEmpty() ? -1 : 0;
            m_onSelectionChanged();
            update();
            return;
        }
        if (event->key() == Qt::Key_Escape && !m_selected.isEmpty()) {
            m_selected.clear();
            m_anchorIndex = -1;
            m_onSelectionChanged();
            update();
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
        const int contentHeight = static_cast<int>(std::ceil(m_layout.totalHeight));
        if (minimumHeight() != contentHeight)
            setMinimumHeight(contentHeight);
        update();
    }

    int indexAt(const QPointF &pos) const
    {
        for (const TimelineEntry &entry : m_layout.entries) {
            if (pos.y() < entry.start || pos.y() >= entry.start + entry.height)
                continue;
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
        const auto it = m_thumbnails.constFind(photo.path);
        if (it != m_thumbnails.constEnd() && !it->isNull()) {
            const QPixmap &pixmap = *it;
            const int turns = ((m_rotations.value(photo.path, 0) % 4) + 4) % 4;
            const double rectWidth = turns % 2 == 0 ? rect.width() : rect.height();
            const double rectHeight = turns % 2 == 0 ? rect.height() : rect.width();
            const double scale =
                std::max(rectWidth / pixmap.width(), rectHeight / pixmap.height());
            const double targetWidth = pixmap.width() * scale;
            const double targetHeight = pixmap.height() * scale;
            painter.translate(rect.center());
            if (turns != 0)
                painter.rotate(turns * 90.0);
            painter.drawPixmap(QRectF(-targetWidth / 2.0, -targetHeight / 2.0, targetWidth,
                                      targetHeight),
                               pixmap, QRectF(pixmap.rect()));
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

    std::function<void()> m_onSelectionChanged;
    std::function<void(int)> m_onPhotoActivated;
    QVector<PhotoItem> m_photos;
    QHash<QString, int> m_indexByPath;
    QVector<DateSection> m_sections;
    QMap<QString, int> m_rotations;
    QHash<QString, QPixmap> m_thumbnails;
    GridLayout m_layout;
    int m_zoomLevel = ZoomLevels::Default;
    QSet<int> m_selected;
    int m_anchorIndex = -1;
};

PhotoGridWidget::PhotoGridWidget(QWidget *parent) : QScrollArea(parent)
{
    setFrameShape(QFrame::NoFrame);
    setWidgetResizable(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_canvas = new GridCanvas([this] { emit selectionChanged(); },
                              [this](int index) { emit photoActivated(index); }, this);
    setWidget(m_canvas);
}

void PhotoGridWidget::setContent(const QVector<DateSection> &sections,
                                 const QMap<QString, int> &rotationOverrides)
{
    m_canvas->setContent(sections, rotationOverrides);
    verticalScrollBar()->setValue(0);
}

void PhotoGridWidget::clear()
{
    setContent({}, {});
}

void PhotoGridWidget::setZoomLevel(int level)
{
    m_canvas->setZoomLevel(level);
}

void PhotoGridWidget::setThumbnail(const QString &path, const QPixmap &pixmap)
{
    m_canvas->setThumbnail(path, pixmap);
}

void PhotoGridWidget::refreshTheme()
{
    if (m_canvas)
        m_canvas->update();
}

QStringList PhotoGridWidget::selectedPaths() const
{
    return m_canvas->selectedPaths();
}

void PhotoGridWidget::focusGrid()
{
    m_canvas->setFocus(Qt::OtherFocusReason);
}
