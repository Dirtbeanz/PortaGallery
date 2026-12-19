#include "mainwindow.h"

#include "apppaths.h"
#include "thumbnails.h"
#include "viewerwidget.h"

#include <QAction>
#include <QColor>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QIcon>
#include <QImage>
#include <QLabel>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QPixmap>
#include <QPointer>
#include <QRunnable>
#include <QSlider>
#include <QStatusBar>
#include <QVBoxLayout>
#include <QWidget>
#include <QtConcurrent>
#include <functional>

namespace {
const int kZoomSizes[4] = {80, 110, 160, 240};

class LambdaRunnable : public QRunnable {
public:
    explicit LambdaRunnable(std::function<void()> fn) : m_fn(std::move(fn)) {}
    void run() override { m_fn(); }

private:
    std::function<void()> m_fn;
};
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
      m_config(AppPaths::configFile()),
      m_thumbPool()
{
    setWindowTitle(QStringLiteral("PortaGallery"));
    resize(1100, 750);
    m_thumbPool.setMaxThreadCount(3);

    m_config.load();
    if (!m_db.open(AppPaths::databaseFile()))
        m_dbError = m_db.lastError();

    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    m_grid = new QListWidget(central);
    m_grid->setViewMode(QListView::IconMode);
    m_grid->setResizeMode(QListView::Adjust);
    m_grid->setMovement(QListView::Static);
    m_grid->setUniformItemSizes(false);
    m_grid->setWordWrap(true);
    m_grid->setSpacing(6);
    m_grid->setIconSize(QSize(160, 160));
    m_grid->setGridSize(QSize(184, 204));
    m_grid->setSelectionMode(QAbstractItemView::SingleSelection);
    layout->addWidget(m_grid, 1);
    setCentralWidget(central);

    auto *zoomRow = new QWidget(central);
    auto *zoomLayout = new QHBoxLayout(zoomRow);
    zoomLayout->setContentsMargins(8, 4, 8, 4);
    zoomLayout->addWidget(new QLabel(QStringLiteral("Zoom"), zoomRow));
    m_zoom = new QSlider(Qt::Horizontal, zoomRow);
    m_zoom->setRange(0, 3);
    m_zoom->setValue(2);
    m_zoom->setMaximumWidth(180);
    zoomLayout->addWidget(m_zoom);
    zoomLayout->addStretch(1);
    layout->addWidget(zoomRow);
    connect(m_zoom, &QSlider::valueChanged, this, &MainWindow::applyZoom);

    m_status = new QLabel(this);
    statusBar()->addWidget(m_status, 1);

    QMenu *library = menuBar()->addMenu(QStringLiteral("&Library"));
    QAction *choose = library->addAction(QStringLiteral("&Choose Folder..."));
    choose->setShortcut(QKeySequence(QStringLiteral("Ctrl+O")));
    connect(choose, &QAction::triggered, this, &MainWindow::chooseLibrary);
    QAction *rescanAction = library->addAction(QStringLiteral("&Rescan"));
    rescanAction->setShortcut(QKeySequence(QStringLiteral("F5")));
    connect(rescanAction, &QAction::triggered, this, &MainWindow::rescan);
    QAction *hidden = library->addAction(QStringLiteral("Show &Hidden Folders"));
    hidden->setCheckable(true);
    hidden->setChecked(m_config.showHiddenFolders);
    connect(hidden, &QAction::toggled, this, &MainWindow::setShowHidden);
    library->addSeparator();
    QAction *quit = library->addAction(QStringLiteral("&Quit"));
    quit->setShortcut(QKeySequence(QStringLiteral("Ctrl+Q")));
    connect(quit, &QAction::triggered, this, &QWidget::close);

    connect(m_grid, &QListWidget::itemDoubleClicked,
            this, &MainWindow::onItemDoubleClicked);
    connect(&m_scanWatcher, &QFutureWatcher<QVector<PhotoItem>>::finished,
            this, &MainWindow::onScanFinished);

    applyZoom(m_zoom->value());
    updateStatus();
    if (m_config.isConfigured)
        rescan();
}

MainWindow::~MainWindow()
{
    if (m_generation)
        m_generation->store(false);
    m_scanWatcher.waitForFinished();
    m_thumbPool.waitForDone();
}

void MainWindow::chooseLibrary()
{
    const QString dir = QFileDialog::getExistingDirectory(
        this, QStringLiteral("Choose photo library"), m_config.libraryPath);
    if (dir.isEmpty())
        return;
    if (!m_config.saveLibraryPath(dir)) {
        QMessageBox::warning(this, QStringLiteral("PortaGallery"), m_config.lastError);
        return;
    }
    rescan();
}

void MainWindow::setShowHidden(bool value)
{
    if (!m_config.saveShowHiddenFolders(value)) {
        QMessageBox::warning(this, QStringLiteral("PortaGallery"), m_config.lastError);
        return;
    }
    if (m_config.isConfigured)
        rescan();
}

void MainWindow::rescan()
{
    if (m_generation)
        m_generation->store(false);
    m_generation = std::make_shared<std::atomic_bool>(true);
    m_thumbPool.clear();
    m_grid->clear();
    m_items.clear();
    if (!m_config.isConfigured) {
        updateStatus();
        return;
    }
    m_status->setText(QStringLiteral("Scanning %1 ...").arg(m_config.libraryPath));
    const QString root = m_config.libraryPath;
    const bool hidden = m_config.showHiddenFolders;
    // A member watcher stops watching the old scan when a new one starts,
    // so an older scan cannot overwrite the grid.
    m_scanWatcher.setFuture(QtConcurrent::run([root, hidden] {
        return Scanner(hidden).scan(root);
    }));
}

void MainWindow::onScanFinished()
{
    if (!m_scanWatcher.isFinished())
        return;
    m_items = m_scanWatcher.result();
    if (m_items.isEmpty())
        m_status->setText(QStringLiteral("No photos found."));
    QVector<CachedPhoto> cache;
    cache.reserve(m_items.size());
    for (const PhotoItem &p : m_items) {
        CachedPhoto c;
        c.path = p.path;
        c.name = p.name;
        c.album = p.album;
        c.sizeBytes = p.sizeBytes;
        c.modifiedAt = p.modifiedAtMs;
        c.isVideo = p.isVideo;
        c.aspectRatio = p.aspectRatio;
        c.dateTaken = p.dateTakenMs;
        cache.push_back(c);
    }
    if (m_db.isOpen())
        m_db.savePhotoCache(cache);

    m_grid->setUpdatesEnabled(false);
    QPixmap placeholder(160, 160);
    placeholder.fill(QColor(60, 60, 66));
    for (int i = 0; i < m_items.size(); i++) {
        auto *listItem = new QListWidgetItem(m_items[i].name);
        listItem->setIcon(QIcon(placeholder));
        listItem->setData(Qt::UserRole, i);
        listItem->setToolTip(m_items[i].isVideo
                                 ? QStringLiteral("Video · %1").arg(m_items[i].path)
                                 : m_items[i].path);
        listItem->setTextAlignment(Qt::AlignHCenter | Qt::AlignTop);
        m_grid->addItem(listItem);
    }
    m_grid->setUpdatesEnabled(true);
    updateStatus();
    scheduleThumbnails();
}

void MainWindow::scheduleThumbnails()
{
    auto generation = m_generation;
    if (!generation || m_items.isEmpty())
        return;
    const QString cacheDir = AppPaths::thumbnailsDir();
    ThumbnailCache cache(cacheDir);
    QPointer<MainWindow> self(this);
    const int zoomSize = kZoomSizes[qBound(0, m_zoom->value(), 3)];

    for (int i = 0; i < m_items.size(); i++) {
        const PhotoItem item = m_items[i];
        auto work = [self, generation, item, cache, i, zoomSize] {
            if (!generation->load())
                return;
            const QString path = cache.get(item);
            if (path.isEmpty() || !generation->load())
                return;
            QImage image(path);
            if (image.isNull())
                return;
            const QImage scaled = image.scaled(zoomSize, zoomSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            const QPixmap pixmap = QPixmap::fromImage(scaled);
            QMetaObject::invokeMethod(self, [self, generation, i, pixmap, path] {
                if (!self || !generation->load())
                    return;
                if (auto *row = self->m_grid->item(i))
                    row->setIcon(QIcon(pixmap));
            }, Qt::QueuedConnection);
        };
        m_thumbPool.start(new LambdaRunnable(work));
    }
}

void MainWindow::applyZoom(int level)
{
    const int size = kZoomSizes[qBound(0, level, 3)];
    m_grid->setIconSize(QSize(size, size));
    m_grid->setGridSize(QSize(size + 24, size + 44));
}

void MainWindow::onItemDoubleClicked()
{
    auto *row = m_grid->currentItem();
    if (!row)
        return;
    const int index = row->data(Qt::UserRole).toInt();
    if (index < 0 || index >= m_items.size())
        return;
    ViewerDialog viewer(m_items, index, m_config.libraryPath, &m_db, this);
    viewer.exec();
    if (viewer.changed())
        rescan();
}

void MainWindow::updateStatus()
{
    if (!m_config.isConfigured) {
        m_status->setText(QStringLiteral("No library set. Use Library > Choose Folder..."));
        return;
    }
    if (!m_dbError.isEmpty())
        m_status->setText(QStringLiteral("%1 items · database error: %2").arg(m_items.size()).arg(m_dbError));
    else
        m_status->setText(QStringLiteral("%1 items · %2").arg(m_items.size()).arg(m_config.libraryPath));
}
