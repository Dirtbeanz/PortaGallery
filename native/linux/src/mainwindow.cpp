#include "mainwindow.h"

#include "apppaths.h"
#include "librarymodel.h"
#include "thumbnails.h"
#include "viewerwidget.h"

#include <QAction>
#include <QColor>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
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
    m_model = new LibraryModel(&m_db, {}, this);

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
    connect(m_model, &LibraryModel::photosChanged, this, &MainWindow::onPhotosChanged);
    connect(m_model, &LibraryModel::scanningChanged, this, &MainWindow::updateStatus);

    applyZoom(m_zoom->value());
    updateStatus();
    if (m_config.isConfigured)
        m_model->loadCachedAndRescan(m_config.libraryPath, m_config.showHiddenFolders);
}

MainWindow::~MainWindow()
{
    if (m_generation)
        m_generation->store(false);
    // Delete the model before m_db so a running scan cannot touch a dead database.
    delete m_model;
    m_model = nullptr;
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
    m_model->rescan(m_config.libraryPath, m_config.showHiddenFolders);
}

void MainWindow::onPhotosChanged(const QVector<PhotoItem> &photos)
{
    if (m_generation)
        m_generation->store(false);
    m_generation = std::make_shared<std::atomic_bool>(true);
    m_thumbPool.clear();
    m_items = photos;

    m_grid->setUpdatesEnabled(false);
    m_grid->clear();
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
    if (m_model && m_model->isScanning()) {
        if (m_items.isEmpty())
            m_status->setText(QStringLiteral("Scanning %1 ...").arg(m_config.libraryPath));
        else
            m_status->setText(QStringLiteral("%1 items from cache · scanning...").arg(m_items.size()));
        return;
    }
    if (m_items.isEmpty()) {
        m_status->setText(QStringLiteral("No photos found."));
        return;
    }
    if (!m_dbError.isEmpty())
        m_status->setText(QStringLiteral("%1 items · database error: %2").arg(m_items.size()).arg(m_dbError));
    else
        m_status->setText(QStringLiteral("%1 items · %2").arg(m_items.size()).arg(m_config.libraryPath));
}
