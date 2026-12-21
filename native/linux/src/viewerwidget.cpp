#include "viewerwidget.h"

#include "diagnostics.h"
#include "libraryops.h"
#include "photoinfo.h"
#include "theme.h"
#include "videoplayer.h"
#include "videowidget.h"

#include <QDateEdit>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QTransform>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

ImageView::ImageView(QWidget *parent) : QWidget(parent)
{
    setMinimumSize(480, 360);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(false);
}

void ImageView::setImage(const QImage &image)
{
    m_image = image;
    m_message.clear();
    m_offset = QPointF();
    clampOffset();
    update();
}

void ImageView::setMessage(const QString &message)
{
    m_image = QImage();
    m_message = message;
    m_offset = QPointF();
    update();
}

void ImageView::setZoom(double zoom)
{
    m_zoom = std::max(1.0, zoom);
    if (m_zoom <= 1.0)
        m_offset = QPointF();
    clampOffset();
    update();
}

void ImageView::clampOffset()
{
    if (m_image.isNull() || m_zoom <= 1.0) {
        m_offset = QPointF();
        return;
    }
    const double fit = std::min(double(width()) / m_image.width(), double(height()) / m_image.height());
    const double scale = fit * m_zoom;
    const double maxX = std::max(0.0, (m_image.width() * scale - width()) / 2.0);
    const double maxY = std::max(0.0, (m_image.height() * scale - height()) / 2.0);
    m_offset.setX(std::clamp(m_offset.x(), -maxX, maxX));
    m_offset.setY(std::clamp(m_offset.y(), -maxY, maxY));
}

void ImageView::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.fillRect(rect(), QColor(0x0c, 0x0d, 0x10));
    if (m_image.isNull()) {
        painter.setPen(QColor(0x9c, 0xa3, 0xaf));
        painter.drawText(rect(), Qt::AlignCenter | Qt::TextWordWrap, m_message);
        return;
    }
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    const double fit = std::min(double(width()) / m_image.width(), double(height()) / m_image.height());
    const double scale = fit * m_zoom;
    const QSizeF size(m_image.width() * scale, m_image.height() * scale);
    const QPointF center(width() / 2.0 + m_offset.x(), height() / 2.0 + m_offset.y());
    const QRectF target(center.x() - size.width() / 2.0, center.y() - size.height() / 2.0,
                        size.width(), size.height());
    painter.drawImage(target, m_image);
}

void ImageView::wheelEvent(QWheelEvent *event)
{
    if (event->angleDelta().y() != 0) {
        emit zoomStepRequested(event->angleDelta().y() > 0 ? 1 : -1);
        event->accept();
        return;
    }
    QWidget::wheelEvent(event);
}

void ImageView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && !m_image.isNull() && m_zoom > 1.0) {
        m_dragging = true;
        m_lastPos = event->position();
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void ImageView::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragging) {
        m_offset += event->position() - m_lastPos;
        m_lastPos = event->position();
        clampOffset();
        update();
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void ImageView::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_dragging) {
        m_dragging = false;
        unsetCursor();
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void ImageView::mouseDoubleClickEvent(QMouseEvent *event)
{
    emit resetRequested();
    event->accept();
}

void ImageView::resizeEvent(QResizeEvent *event)
{
    clampOffset();
    QWidget::resizeEvent(event);
}

namespace {

QString html(const QString &text)
{
    return text.toHtmlEscaped();
}

QString infoLine(const QString &label, const QString &value)
{
    if (value.isEmpty())
        return {};
    return QStringLiteral("<b>%1:</b> %2<br>").arg(html(label), html(value));
}

} // namespace

ViewerDialog::ViewerDialog(QVector<PhotoItem> items, int startIndex, const QString &libraryRoot,
                           Database *db, QWidget *parent, DiagnosticLog *diagnostics)
    : QDialog(parent),
      m_items(std::move(items)),
      m_state(m_items.size()),
      m_libraryRoot(libraryRoot),
      m_db(db),
      m_diagnostics(diagnostics)
{
    setWindowTitle(QStringLiteral("PortaGallery Viewer"));
    resize(1200, 800);
    setModal(true);
    setStyleSheet(Theme::viewerStyleSheet());
    m_state.setIndex(startIndex);

    if (m_db && m_db->isOpen()) {
        m_rotations = m_db->rotationOverrides();
        for (const QString &path : m_db->favoritePaths())
            m_favorites.insert(path);
        m_dateOverrides = m_db->dateOverrides();
        m_notes = m_db->allNotes();
    }

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    auto *topBar = new QWidget(this);
    auto *top = new QHBoxLayout(topBar);
    top->setContentsMargins(12, 10, 12, 10);
    top->setSpacing(6);
    auto *previous = new QPushButton(QStringLiteral("◀ Previous"), topBar);
    previous->setToolTip(QStringLiteral("Previous photo (Left)"));
    auto *next = new QPushButton(QStringLiteral("Next ▶"), topBar);
    next->setToolTip(QStringLiteral("Next photo (Right)"));
    m_counter = new QLabel(topBar);
    m_zoomLabel = new QLabel(topBar);
    m_favoriteButton = new QPushButton(topBar);
    m_favoriteButton->setToolTip(QStringLiteral("Toggle favorite (F)"));
    auto *rotateLeft = new QPushButton(QStringLiteral("⟲ Rotate left"), topBar);
    rotateLeft->setToolTip(QStringLiteral("Rotate left (Shift+R)"));
    auto *rotateRight = new QPushButton(QStringLiteral("⟳ Rotate right"), topBar);
    rotateRight->setToolTip(QStringLiteral("Rotate right (R)"));
    auto *trash = new QPushButton(QStringLiteral("Trash"), topBar);
    trash->setToolTip(QStringLiteral("Move to trash (Delete)"));
    trash->setProperty("danger", true);
    m_openExternalButton = new QPushButton(QStringLiteral("Open with system player"), topBar);
    m_openExternalButton->setToolTip(QStringLiteral("Open this video in mpv, VLC, or another system player"));
    m_openExternalButton->setVisible(false);
    auto *close = new QPushButton(QStringLiteral("Close"), topBar);
    close->setToolTip(QStringLiteral("Close viewer (Esc)"));
    for (QPushButton *button : {previous, next, m_favoriteButton, rotateLeft, rotateRight, trash,
                                m_openExternalButton, close})
        button->setFocusPolicy(Qt::NoFocus);

    top->addWidget(previous);
    top->addWidget(next);
    top->addWidget(m_counter);
    top->addSpacing(12);
    top->addWidget(m_zoomLabel);
    top->addStretch(1);
    top->addWidget(m_favoriteButton);
    top->addWidget(rotateLeft);
    top->addWidget(rotateRight);
    top->addWidget(trash);
    top->addWidget(m_openExternalButton);
    top->addWidget(close);
    root->addWidget(topBar);

    auto *body = new QHBoxLayout();
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);
    m_mediaStack = new QStackedWidget(this);
    m_view = new ImageView(m_mediaStack);
    m_video = new VideoPlayerWidget(m_diagnostics, m_mediaStack);
    m_mediaStack->addWidget(m_view);
    m_mediaStack->addWidget(m_video);
    body->addWidget(m_mediaStack, 1);
    auto *infoPanel = new QWidget(this);
    infoPanel->setObjectName(QStringLiteral("viewerPanel"));
    infoPanel->setAttribute(Qt::WA_StyledBackground, true);
    infoPanel->setMinimumWidth(260);
    infoPanel->setMaximumWidth(300);
    auto *infoLayout = new QVBoxLayout(infoPanel);
    infoLayout->setContentsMargins(14, 14, 14, 12);
    infoLayout->setSpacing(8);
    m_info = new QLabel(infoPanel);
    m_info->setTextFormat(Qt::RichText);
    m_info->setWordWrap(true);
    m_info->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_info->setTextInteractionFlags(Qt::TextSelectableByMouse);
    infoLayout->addWidget(m_info, 1);
    m_editDateButton = new QPushButton(QStringLiteral("Edit Date..."), infoPanel);
    m_clearDateButton = new QPushButton(QStringLiteral("Clear Date"), infoPanel);
    m_editNotesButton = new QPushButton(QStringLiteral("Edit Tags && Comment..."), infoPanel);
    for (QPushButton *button : {m_editDateButton, m_clearDateButton, m_editNotesButton}) {
        button->setFocusPolicy(Qt::NoFocus);
        infoLayout->addWidget(button);
    }
    body->addWidget(infoPanel);
    root->addLayout(body, 1);

    auto *hint = new QLabel(QStringLiteral(
        "←/→: previous/next · Home/End: first/last · Space: play/pause (video) · +/- or wheel: zoom · "
        "0 or double-click: fit · R: rotate right · Shift+R: rotate left · F: favorite · Delete: trash · Esc: close"), this);
    hint->setWordWrap(true);
    hint->setObjectName(QStringLiteral("viewerHint"));
    root->addWidget(hint);

    connect(previous, &QPushButton::clicked, this, [this] { navigate(-1); });
    connect(next, &QPushButton::clicked, this, [this] { navigate(1); });
    connect(rotateLeft, &QPushButton::clicked, this, [this] { rotate(-1); });
    connect(rotateRight, &QPushButton::clicked, this, [this] { rotate(1); });
    connect(m_favoriteButton, &QPushButton::clicked, this, &ViewerDialog::toggleFavorite);
    connect(m_editDateButton, &QPushButton::clicked, this, &ViewerDialog::editDate);
    connect(m_clearDateButton, &QPushButton::clicked, this, &ViewerDialog::clearDate);
    connect(m_editNotesButton, &QPushButton::clicked, this, &ViewerDialog::editNotes);
    connect(trash, &QPushButton::clicked, this, &ViewerDialog::trashCurrent);
    connect(m_openExternalButton, &QPushButton::clicked, this, &ViewerDialog::openExternal);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_video, &VideoPlayerWidget::playbackFailed, this, &ViewerDialog::onVideoFailed);
    connect(m_view, &ImageView::zoomStepRequested, this, [this](int direction) {
        if (direction > 0)
            m_state.zoomIn();
        else
            m_state.zoomOut();
        applyZoom();
    });
    connect(m_view, &ImageView::resetRequested, this, [this] {
        m_state.resetZoom();
        applyZoom();
    });

    if (m_items.isEmpty())
        accept();
    else
        loadCurrent();
}

void ViewerDialog::loadCurrent()
{
    if (m_items.isEmpty() || m_state.index() < 0 || m_state.index() >= m_items.size())
        return;
    const PhotoItem &item = m_items[m_state.index()];
    m_state.setRotationTurns(m_rotations.value(item.path, 0));
    const int turns = m_state.rotationTurns();
    if (item.isVideo) {
        m_mediaStack->setCurrentWidget(m_video);
        m_openExternalButton->setVisible(true);
        if (m_diagnostics)
            m_diagnostics->log(QStringLiteral("VIDEO open path=%1").arg(item.path));
        m_video->play(item.path);
    } else {
        m_video->stop();
        QImage image;
        QImageReader reader(item.path);
        reader.setAutoTransform(true);
        image = reader.read();
        if (!image.isNull() && turns != 0)
            image = image.transformed(QTransform().rotate(90 * turns));
        m_mediaStack->setCurrentWidget(m_view);
        if (image.isNull())
            m_view->setMessage(QStringLiteral("Could not load this image."));
        else
            m_view->setImage(image);
        m_openExternalButton->setVisible(false);
    }
    applyZoom();
    updateInfo();
    updateButtons();
}

void ViewerDialog::onVideoFailed(const QString &path, const QString &message)
{
    if (m_items.isEmpty() || m_state.index() >= m_items.size())
        return;
    const PhotoItem &item = m_items[m_state.index()];
    if (!item.isVideo || item.path != path)
        return;
    if (m_diagnostics)
        m_diagnostics->log(QStringLiteral("VIDEO failed path=%1 message=%2").arg(item.path, message));
    m_video->stop();
    m_mediaStack->setCurrentWidget(m_view);
    m_view->setMessage(QStringLiteral("%1\nUse \"Open with system player\" to play it.").arg(message));
    m_openExternalButton->setVisible(true);
}

void ViewerDialog::openExternal()
{
    if (m_items.isEmpty() || m_state.index() >= m_items.size())
        return;
    const PhotoItem &item = m_items[m_state.index()];
    if (!item.isVideo)
        return;
    m_video->pause();
    QString error;
    if (!ExternalPlayer::launch(item.path, &error)) {
        if (m_diagnostics)
            m_diagnostics->log(QStringLiteral("OPEN WITH failed path=%1 error=%2").arg(item.path, error));
        QMessageBox::warning(this, QStringLiteral("Open with system player"),
                             QStringLiteral("Could not open the video in a system player.\n%1\n\n"
                                            "Install mpv, VLC, or another player.").arg(error));
        return;
    }
    if (m_diagnostics)
        m_diagnostics->log(QStringLiteral("OPEN WITH path=%1").arg(item.path));
}

void ViewerDialog::applyZoom()
{
    m_view->setZoom(m_state.zoom());
    m_zoomLabel->setText(QStringLiteral("Zoom %1%").arg(qRound(m_state.zoom() * 100)));
}

void ViewerDialog::updateButtons()
{
    m_counter->setText(QStringLiteral("%1 / %2").arg(m_state.index() + 1).arg(m_state.count()));
    const PhotoItem &item = m_items[m_state.index()];
    const bool favorite = m_favorites.contains(item.path);
    m_favoriteButton->setText(favorite ? QStringLiteral("★ Favorite") : QStringLiteral("☆ Favorite"));
    m_clearDateButton->setVisible(m_dateOverrides.contains(item.path));
}

QString ViewerDialog::buildInfoHtml() const
{
    if (m_items.isEmpty() || m_state.index() >= m_items.size())
        return {};
    const PhotoItem &item = m_items[m_state.index()];
    const PhotoMetadata meta = PhotoInfo::read(item.path);
    const int turns = m_state.rotationTurns();

    QString out;
    out += QStringLiteral("<b>%1</b><br><br>").arg(html(item.name));
    out += infoLine(QStringLiteral("Folder"), item.album.isEmpty() ? QStringLiteral("Library root") : item.album);
    if (meta.width > 0 && meta.height > 0)
        out += infoLine(QStringLiteral("Dimensions"), QStringLiteral("%1 × %2").arg(meta.width).arg(meta.height));
    const auto overrideDate = m_dateOverrides.constFind(item.path);
    const qint64 dateMs = overrideDate != m_dateOverrides.constEnd() ? *overrideDate
                          : meta.dateTakenMs ? *meta.dateTakenMs
                                             : item.modifiedAtMs;
    out += infoLine(overrideDate != m_dateOverrides.constEnd() ? QStringLiteral("Date taken (override)")
                                                               : QStringLiteral("Date taken"),
                    QDateTime::fromMSecsSinceEpoch(dateMs).toString(QStringLiteral("yyyy-MM-dd HH:mm")));
    out += infoLine(QStringLiteral("Camera make"), meta.cameraMake);
    out += infoLine(QStringLiteral("Camera model"), meta.cameraModel);
    out += infoLine(QStringLiteral("ISO"), meta.iso);
    out += infoLine(QStringLiteral("Aperture"), meta.aperture);
    out += infoLine(QStringLiteral("Shutter"), meta.shutterSpeed);
    out += infoLine(QStringLiteral("Focal length"), meta.focalLength);
    if (meta.gpsLatitude && meta.gpsLongitude) {
        out += infoLine(QStringLiteral("Location"),
                        QStringLiteral("%1, %2").arg(*meta.gpsLatitude, 0, 'f', 5).arg(*meta.gpsLongitude, 0, 'f', 5));
    }
    const auto notes = m_notes.constFind(item.path);
    if (notes != m_notes.constEnd()) {
        if (!notes->tags.isEmpty())
            out += infoLine(QStringLiteral("Tags"), notes->tags.join(QStringLiteral(", ")));
        if (!notes->comment.isEmpty())
            out += infoLine(QStringLiteral("Comment"), notes->comment);
    }
    out += infoLine(QStringLiteral("Rotate"), QStringLiteral("%1°").arg(turns * 90));
    out += infoLine(QStringLiteral("Favorite"), m_favorites.contains(item.path) ? QStringLiteral("Yes") : QStringLiteral("No"));
    out += infoLine(QStringLiteral("Type"), item.isVideo ? QStringLiteral("Video") : QStringLiteral("Photo"));
    return out;
}

void ViewerDialog::updateInfo()
{
    m_info->setText(buildInfoHtml());
}

void ViewerDialog::navigate(int delta)
{
    if (m_state.count() <= 1)
        return;
    if (delta > 0)
        m_state.next();
    else
        m_state.previous();
    m_state.resetZoom();
    loadCurrent();
}

void ViewerDialog::rotate(int delta)
{
    if (m_items.isEmpty())
        return;
    const PhotoItem &item = m_items[m_state.index()];
    const QString path = item.path;
    if (delta > 0)
        m_state.rotateRight();
    else
        m_state.rotateLeft();
    const int turns = m_state.rotationTurns();
    m_rotations.insert(path, turns);
    if (m_db && m_db->isOpen())
        m_db->setRotationOverride(path, turns);
    if (item.isVideo) {
        updateInfo();
        return;
    }
    m_state.resetZoom();
    loadCurrent();
}

void ViewerDialog::toggleFavorite()
{
    if (m_items.isEmpty())
        return;
    const QString path = m_items[m_state.index()].path;
    if (m_favorites.contains(path)) {
        m_favorites.remove(path);
        if (m_db && m_db->isOpen())
            m_db->removeFavorite(path);
    } else {
        m_favorites.insert(path);
        if (m_db && m_db->isOpen())
            m_db->addFavorite(path, QDateTime::currentMSecsSinceEpoch());
    }
    m_changed = true;
    updateInfo();
    updateButtons();
}

void ViewerDialog::editDate()
{
    if (m_items.isEmpty())
        return;
    const PhotoItem &item = m_items[m_state.index()];
    const auto overrideDate = m_dateOverrides.constFind(item.path);
    qint64 initial = item.modifiedAtMs;
    if (overrideDate != m_dateOverrides.constEnd()) {
        initial = *overrideDate;
    } else {
        const PhotoMetadata meta = PhotoInfo::read(item.path);
        if (meta.dateTakenMs)
            initial = *meta.dateTakenMs;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Edit Date"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout();
    auto *dateEdit = new QDateEdit(ViewerEdits::dateFromMs(initial), &dialog);
    dateEdit->setCalendarPopup(true);
    dateEdit->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
    dateEdit->setDateRange(QDate(1900, 1, 1), QDate(2100, 12, 31));
    form->addRow(QStringLiteral("Date taken:"), dateEdit);
    layout->addLayout(form);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    if (dialog.exec() != QDialog::Accepted)
        return;

    const qint64 dateMs = ViewerEdits::startOfDayMs(dateEdit->date());
    if (overrideDate != m_dateOverrides.constEnd() && *overrideDate == dateMs)
        return;
    m_dateOverrides.insert(item.path, dateMs);
    if (m_db && m_db->isOpen())
        m_db->setDateOverride(item.path, dateMs);
    m_changed = true;
    updateInfo();
    updateButtons();
}

void ViewerDialog::clearDate()
{
    if (m_items.isEmpty())
        return;
    const QString path = m_items[m_state.index()].path;
    if (!m_dateOverrides.contains(path))
        return;
    m_dateOverrides.remove(path);
    if (m_db && m_db->isOpen())
        m_db->clearDateOverride(path);
    m_changed = true;
    updateInfo();
    updateButtons();
}

void ViewerDialog::editNotes()
{
    if (m_items.isEmpty())
        return;
    const PhotoItem &item = m_items[m_state.index()];
    const PhotoNotes current = m_notes.value(item.path);

    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Tags & Comment"));
    dialog.resize(420, 260);
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout();
    auto *tagsEdit = new QLineEdit(current.tags.join(QStringLiteral(", ")), &dialog);
    tagsEdit->setPlaceholderText(QStringLiteral("beach, family, 2024..."));
    auto *commentEdit = new QPlainTextEdit(&dialog);
    commentEdit->setPlainText(current.comment);
    form->addRow(QStringLiteral("Tags:"), tagsEdit);
    form->addRow(QStringLiteral("Comment:"), commentEdit);
    layout->addLayout(form, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Save"));
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    if (dialog.exec() != QDialog::Accepted)
        return;

    const QStringList tags = ViewerEdits::parseTags(tagsEdit->text());
    const QString comment = commentEdit->toPlainText().trimmed();
    if (tags == current.tags && comment == current.comment)
        return;
    if (tags.isEmpty() && comment.isEmpty()) {
        m_notes.remove(item.path);
        if (m_db && m_db->isOpen())
            m_db->removeNotes(item.path);
    } else {
        m_notes.insert(item.path, PhotoNotes{tags, comment});
        if (m_db && m_db->isOpen())
            m_db->saveNotes(item.path, tags, comment);
    }
    m_changed = true;
    updateInfo();
}

void ViewerDialog::trashCurrent()
{
    if (m_items.isEmpty())
        return;
    const int index = m_state.index();
    const PhotoItem item = m_items[index];
    const auto answer = QMessageBox::question(
        this, QStringLiteral("Move to trash"),
        QStringLiteral("Move \"%1\" to the trash?").arg(item.name));
    if (answer != QMessageBox::Yes)
        return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const auto entry = LibraryOps::trashPhoto(m_libraryRoot, item.path, now);
    if (!entry) {
        QMessageBox::warning(this, QStringLiteral("Move to trash"),
                             QStringLiteral("Could not move the file to the trash."));
        return;
    }
    if (m_db && m_db->isOpen())
        m_db->addTrashItem(*entry);
    m_changed = true;
    m_favorites.remove(item.path);
    m_rotations.remove(item.path);
    m_dateOverrides.remove(item.path);
    m_notes.remove(item.path);
    m_items.remove(index);
    if (m_items.isEmpty()) {
        accept();
        return;
    }
    m_state.setCount(static_cast<int>(m_items.size()));
    m_state.setIndex(std::min(index, static_cast<int>(m_items.size()) - 1));
    m_state.resetZoom();
    loadCurrent();
}

void ViewerDialog::keyPressEvent(QKeyEvent *event)
{
    const int key = event->key();
    const bool shift = event->modifiers().testFlag(Qt::ShiftModifier);
    switch (key) {
    case Qt::Key_Left:
        navigate(-1);
        return;
    case Qt::Key_Right:
        navigate(1);
        return;
    case Qt::Key_Home:
        if (m_state.first()) {
            m_state.resetZoom();
            loadCurrent();
        }
        return;
    case Qt::Key_End:
        if (m_state.last()) {
            m_state.resetZoom();
            loadCurrent();
        }
        return;
    case Qt::Key_Plus:
    case Qt::Key_Equal:
        m_state.zoomIn();
        applyZoom();
        return;
    case Qt::Key_Minus:
        m_state.zoomOut();
        applyZoom();
        return;
    case Qt::Key_0:
        m_state.resetZoom();
        applyZoom();
        return;
    case Qt::Key_Space:
        if (!m_items.isEmpty() && m_state.index() < m_items.size() &&
            m_items[m_state.index()].isVideo && m_mediaStack->currentWidget() == m_video) {
            m_video->togglePause();
            return;
        }
        break;
    case Qt::Key_F:
        toggleFavorite();
        return;
    case Qt::Key_R:
        rotate(shift ? -1 : 1);
        return;
    case Qt::Key_Delete:
        trashCurrent();
        return;
    case Qt::Key_Escape:
        reject();
        return;
    default:
        QDialog::keyPressEvent(event);
    }
}
