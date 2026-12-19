#include "mainwindow.h"

#include "apppaths.h"
#include "librarymodel.h"
#include "libraryops.h"
#include "organize.h"
#include "thumbnails.h"
#include "viewerwidget.h"

#include <QAction>
#include <QColor>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QImage>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QPixmap>
#include <QPointer>
#include <QPushButton>
#include <QRunnable>
#include <QSlider>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTabBar>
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

QString photoCountLabel(int count)
{
    return count == 1 ? QStringLiteral("1 photo") : QStringLiteral("%1 photos").arg(count);
}

QWidget *makeListPage(QWidget *parent, QListWidget *&list, const QString &hint,
                      const QVector<QPair<QString, std::function<void()>>> &buttons)
{
    auto *page = new QWidget(parent);
    auto *layout = new QVBoxLayout(page);
    layout->addWidget(new QLabel(hint, page));
    list = new QListWidget(page);
    layout->addWidget(list, 1);
    auto *row = new QHBoxLayout();
    for (const auto &button : buttons) {
        auto *b = new QPushButton(button.first, page);
        b->setFocusPolicy(Qt::NoFocus);
        QObject::connect(b, &QPushButton::clicked, page, button.second);
        row->addWidget(b);
    }
    row->addStretch(1);
    layout->addLayout(row);
    return page;
}
} // namespace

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
    auto *rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(0, 0, 0, 0);

    m_tabs = new QTabBar(central);
    m_tabs->addTab(QStringLiteral("Photos"));
    m_tabs->addTab(QStringLiteral("Albums"));
    m_tabs->addTab(QStringLiteral("Collections"));
    m_tabs->addTab(QStringLiteral("Favorites"));
    m_tabs->addTab(QStringLiteral("Trash"));
    rootLayout->addWidget(m_tabs);

    m_pages = new QStackedWidget(central);
    rootLayout->addWidget(m_pages, 1);

    // Page 0: photo grid (all photos, album detail, or collection detail).
    auto *gridPage = new QWidget(central);
    auto *gridLayout = new QVBoxLayout(gridPage);
    gridLayout->setContentsMargins(0, 0, 0, 0);
    auto *header = new QHBoxLayout();
    m_backButton = new QPushButton(QStringLiteral("← Back"), gridPage);
    m_backButton->setFocusPolicy(Qt::NoFocus);
    m_backButton->setVisible(false);
    m_viewTitle = new QLabel(gridPage);
    m_contextAction = new QPushButton(QStringLiteral("Add to Collection..."), gridPage);
    m_contextAction->setFocusPolicy(Qt::NoFocus);
    header->addWidget(m_backButton);
    header->addWidget(m_viewTitle);
    header->addStretch(1);
    header->addWidget(m_contextAction);
    gridLayout->addLayout(header);

    auto *tools = new QHBoxLayout();
    m_searchEdit = new QLineEdit(gridPage);
    m_searchEdit->setPlaceholderText(QStringLiteral("Search photos..."));
    m_searchEdit->setClearButtonEnabled(true);
    m_searchEdit->setMaximumWidth(260);
    tools->addWidget(m_searchEdit);
    tools->addStretch(1);
    m_favoriteSelectedButton = new QPushButton(QStringLiteral("Favorite Selected"), gridPage);
    m_moveSelectedButton = new QPushButton(QStringLiteral("Move to Album..."), gridPage);
    m_trashSelectedButton = new QPushButton(QStringLiteral("Delete to Trash"), gridPage);
    m_albumRenameButton = new QPushButton(QStringLiteral("Rename Album..."), gridPage);
    m_albumDissolveButton = new QPushButton(QStringLiteral("Dissolve Album"), gridPage);
    m_albumDeleteButton = new QPushButton(QStringLiteral("Delete Album and Photos"), gridPage);
    for (QPushButton *button : {m_favoriteSelectedButton, m_moveSelectedButton, m_trashSelectedButton,
                                m_albumRenameButton, m_albumDissolveButton, m_albumDeleteButton}) {
        button->setFocusPolicy(Qt::NoFocus);
        tools->addWidget(button);
    }
    gridLayout->addLayout(tools);

    m_grid = new QListWidget(gridPage);
    m_grid->setViewMode(QListView::IconMode);
    m_grid->setResizeMode(QListView::Adjust);
    m_grid->setMovement(QListView::Static);
    m_grid->setUniformItemSizes(false);
    m_grid->setWordWrap(true);
    m_grid->setSpacing(6);
    m_grid->setIconSize(QSize(160, 160));
    m_grid->setGridSize(QSize(184, 204));
    m_grid->setSelectionMode(QAbstractItemView::ExtendedSelection);
    gridLayout->addWidget(m_grid, 1);

    auto *zoomRow = new QWidget(gridPage);
    auto *zoomLayout = new QHBoxLayout(zoomRow);
    zoomLayout->setContentsMargins(8, 4, 8, 4);
    zoomLayout->addWidget(new QLabel(QStringLiteral("Zoom"), zoomRow));
    m_zoom = new QSlider(Qt::Horizontal, zoomRow);
    m_zoom->setRange(0, 3);
    m_zoom->setValue(2);
    m_zoom->setMaximumWidth(180);
    zoomLayout->addWidget(m_zoom);
    zoomLayout->addStretch(1);
    gridLayout->addWidget(zoomRow);
    m_pages->addWidget(gridPage);

    // Page 1: folder albums.
    m_pages->addWidget(makeListPage(
        central, m_albumList, QStringLiteral("Folder albums. Double-click an album to open it."), {}));
    // Page 2: virtual collections.
    m_pages->addWidget(makeListPage(
        central, m_collectionList, QStringLiteral("Collections. Double-click a collection to open it."),
        {{QStringLiteral("New Collection"), [this] { newCollection(); }},
         {QStringLiteral("Rename"), [this] { renameCollection(); }},
         {QStringLiteral("Delete"), [this] { deleteCollection(); }},
         {QStringLiteral("Open"), [this] { onCollectionActivated(m_collectionList->currentItem()); }}}));
    // Page 3: trash.
    m_pages->addWidget(makeListPage(
        central, m_trashList, QStringLiteral("Trash. Restored files go back to their original folder."),
        {{QStringLiteral("Restore"), [this] { restoreSelectedTrash(); }},
         {QStringLiteral("Empty Trash"), [this] { emptyTrash(); }}}));

    setCentralWidget(central);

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

    connect(m_zoom, &QSlider::valueChanged, this, &MainWindow::applyZoom);
    connect(m_tabs, &QTabBar::currentChanged, this, &MainWindow::onTabChanged);
    connect(m_grid, &QListWidget::itemDoubleClicked,
            this, &MainWindow::onItemDoubleClicked);
    connect(m_backButton, &QPushButton::clicked, this, &MainWindow::onBack);
    connect(m_contextAction, &QPushButton::clicked, this, &MainWindow::onContextAction);
    connect(m_searchEdit, &QLineEdit::textChanged, this, &MainWindow::onSearchChanged);
    connect(m_grid, &QListWidget::itemSelectionChanged, this, &MainWindow::onSelectionChanged);
    connect(m_favoriteSelectedButton, &QPushButton::clicked, this, &MainWindow::favoriteSelected);
    connect(m_moveSelectedButton, &QPushButton::clicked, this, &MainWindow::moveSelectedToAlbum);
    connect(m_trashSelectedButton, &QPushButton::clicked, this, &MainWindow::trashSelected);
    connect(m_albumRenameButton, &QPushButton::clicked, this, &MainWindow::renameAlbum);
    connect(m_albumDissolveButton, &QPushButton::clicked, this, &MainWindow::dissolveAlbum);
    connect(m_albumDeleteButton, &QPushButton::clicked, this, &MainWindow::deleteAlbum);
    connect(m_albumList, &QListWidget::itemDoubleClicked, this, &MainWindow::onAlbumActivated);
    connect(m_collectionList, &QListWidget::itemDoubleClicked, this, &MainWindow::onCollectionActivated);
    connect(m_model, &LibraryModel::photosChanged, this, &MainWindow::onPhotosChanged);
    connect(m_model, &LibraryModel::scanningChanged, this, &MainWindow::updateStatus);

    applyZoom(m_zoom->value());
    reloadMetadata();
    updateGridHeader();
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
    m_displayed.clear();
    if (!m_config.isConfigured) {
        updateStatus();
        return;
    }
    m_model->rescan(m_config.libraryPath, m_config.showHiddenFolders);
}

void MainWindow::reloadMetadata()
{
    m_favorites.clear();
    m_notes.clear();
    if (!m_db.isOpen())
        return;
    for (const QString &path : m_db.favoritePaths())
        m_favorites.insert(path);
    m_notes = m_db.allNotes();
}

void MainWindow::onPhotosChanged(const QVector<PhotoItem> &photos)
{
    m_items = photos;
    if (m_db.isOpen())
        LibraryModel::applyDateOverrides(m_items, m_db.dateOverrides());
    reloadMetadata();
    const int page = m_pages->currentIndex();
    if (page == 0) {
        refreshGrid();
    } else if (page == 1) {
        refreshAlbumsList();
    } else if (page == 2) {
        refreshCollectionsList();
    } else {
        refreshTrashList();
    }
    updateStatus();
}

void MainWindow::refreshGrid()
{
    if (m_gridMode == GridMode::All) {
        showGrid(Organize::searchPhotos(m_items, m_notes, m_searchEdit->text()));
    } else if (m_gridMode == GridMode::Album) {
        showGrid(Organize::albumPhotos(m_items, m_albumPath));
    } else if (m_gridMode == GridMode::Collection) {
        const QStringList paths = m_db.isOpen() ? m_db.virtualAlbumItems(m_collectionId) : QStringList();
        showGrid(Organize::collectionPhotos(m_items, paths));
    } else {
        showGrid(Organize::favoritePhotos(m_items, m_favorites));
    }
}

void MainWindow::onSearchChanged(const QString &)
{
    if (m_gridMode == GridMode::All)
        refreshGrid();
}

bool MainWindow::allSelectedFavorite() const
{
    const QStringList paths = selectedPhotoPaths();
    if (paths.isEmpty())
        return false;
    for (const QString &path : paths) {
        if (!m_favorites.contains(path))
            return false;
    }
    return true;
}

void MainWindow::onSelectionChanged()
{
    m_favoriteSelectedButton->setText(allSelectedFavorite() ? QStringLiteral("Unfavorite Selected")
                                                             : QStringLiteral("Favorite Selected"));
}

void MainWindow::returnToAlbums()
{
    m_gridMode = GridMode::All;
    m_albumPath.clear();
    m_pages->setCurrentIndex(1);
    updateGridHeader();
    rescan();
}

void MainWindow::showGrid(const QVector<PhotoItem> &photos)
{
    if (m_generation)
        m_generation->store(false);
    m_generation = std::make_shared<std::atomic_bool>(true);
    m_thumbPool.clear();
    m_displayed = photos;

    m_grid->setUpdatesEnabled(false);
    m_grid->clear();
    QPixmap placeholder(160, 160);
    placeholder.fill(QColor(60, 60, 66));
    for (int i = 0; i < m_displayed.size(); i++) {
        auto *listItem = new QListWidgetItem(m_displayed[i].name);
        listItem->setIcon(QIcon(placeholder));
        listItem->setData(Qt::UserRole, i);
        listItem->setToolTip(m_displayed[i].isVideo
                                 ? QStringLiteral("Video · %1").arg(m_displayed[i].path)
                                 : m_displayed[i].path);
        listItem->setTextAlignment(Qt::AlignHCenter | Qt::AlignTop);
        m_grid->addItem(listItem);
    }
    m_grid->setUpdatesEnabled(true);
    updateStatus();
    scheduleThumbnails();
}

void MainWindow::onTabChanged(int index)
{
    if (index == 0) {
        m_gridMode = GridMode::All;
        m_albumPath.clear();
        m_collectionId = -1;
        m_collectionName.clear();
        m_pages->setCurrentIndex(0);
        updateGridHeader();
        refreshGrid();
    } else if (index == 1) {
        m_pages->setCurrentIndex(1);
        refreshAlbumsList();
    } else if (index == 2) {
        m_pages->setCurrentIndex(2);
        refreshCollectionsList();
    } else if (index == 3) {
        m_gridMode = GridMode::Favorites;
        m_albumPath.clear();
        m_collectionId = -1;
        m_collectionName.clear();
        m_pages->setCurrentIndex(0);
        updateGridHeader();
        refreshGrid();
    } else {
        m_pages->setCurrentIndex(3);
        refreshTrashList();
    }
    updateStatus();
}

void MainWindow::onAlbumActivated(QListWidgetItem *item)
{
    if (item)
        openAlbum(item->data(Qt::UserRole).toString());
}

void MainWindow::onCollectionActivated(QListWidgetItem *item)
{
    if (item)
        openCollection(item->data(Qt::UserRole).toLongLong(),
                       item->data(Qt::UserRole + 1).toString());
}

void MainWindow::openAlbum(const QString &path)
{
    m_gridMode = GridMode::Album;
    m_albumPath = path;
    m_collectionId = -1;
    m_collectionName.clear();
    m_pages->setCurrentIndex(0);
    updateGridHeader();
    refreshGrid();
}

void MainWindow::openCollection(qint64 id, const QString &name)
{
    m_gridMode = GridMode::Collection;
    m_collectionId = id;
    m_collectionName = name;
    m_albumPath.clear();
    m_pages->setCurrentIndex(0);
    updateGridHeader();
    refreshGrid();
}

void MainWindow::onBack()
{
    if (m_gridMode == GridMode::Album) {
        m_gridMode = GridMode::All;
        m_albumPath.clear();
        m_pages->setCurrentIndex(1);
        refreshAlbumsList();
    } else if (m_gridMode == GridMode::Collection) {
        m_gridMode = GridMode::All;
        m_collectionId = -1;
        m_collectionName.clear();
        m_pages->setCurrentIndex(2);
        refreshCollectionsList();
    } else {
        m_pages->setCurrentIndex(0);
    }
    updateGridHeader();
    updateStatus();
}

void MainWindow::updateGridHeader()
{
    const bool album = m_gridMode == GridMode::Album;
    m_backButton->setVisible(m_gridMode == GridMode::Album || m_gridMode == GridMode::Collection);
    m_searchEdit->setVisible(m_gridMode == GridMode::All);
    m_albumRenameButton->setVisible(album);
    m_albumDissolveButton->setVisible(album);
    m_albumDeleteButton->setVisible(album);
    const bool canChangeAlbum = album && !m_albumPath.isEmpty();
    m_albumRenameButton->setEnabled(canChangeAlbum);
    m_albumDissolveButton->setEnabled(canChangeAlbum);
    m_albumDeleteButton->setEnabled(canChangeAlbum);
    if (m_gridMode == GridMode::Album) {
        m_viewTitle->setText(QStringLiteral("Album: %1").arg(m_albumPath.isEmpty() ? QStringLiteral("Photos") : m_albumPath));
        m_contextAction->setText(QStringLiteral("Add to Collection..."));
    } else if (m_gridMode == GridMode::Collection) {
        m_viewTitle->setText(QStringLiteral("Collection: %1").arg(m_collectionName));
        m_contextAction->setText(QStringLiteral("Remove from Collection"));
    } else if (m_gridMode == GridMode::Favorites) {
        m_viewTitle->setText(QStringLiteral("Favorites"));
        m_contextAction->setText(QStringLiteral("Add to Collection..."));
    } else {
        m_viewTitle->setText(QStringLiteral("All Photos"));
        m_contextAction->setText(QStringLiteral("Add to Collection..."));
    }
}

void MainWindow::onContextAction()
{
    if (m_gridMode == GridMode::Collection)
        removeSelectedFromCollection();
    else
        addSelectedToCollection();
}

QStringList MainWindow::selectedPhotoPaths() const
{
    QStringList paths;
    for (QListWidgetItem *item : m_grid->selectedItems()) {
        const int index = item->data(Qt::UserRole).toInt();
        if (index >= 0 && index < m_displayed.size())
            paths << m_displayed[index].path;
    }
    return paths;
}

void MainWindow::addSelectedToCollection()
{
    const QStringList paths = selectedPhotoPaths();
    if (paths.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Add to Collection"),
                                 QStringLiteral("Select one or more photos first."));
        return;
    }
    if (!m_db.isOpen())
        return;
    const auto existing = m_db.virtualAlbums();
    QString name;
    if (existing.isEmpty()) {
        bool ok = false;
        name = QInputDialog::getText(this, QStringLiteral("Add to Collection"),
                                     QStringLiteral("New collection name:"), QLineEdit::Normal,
                                     QString(), &ok).trimmed();
        if (!ok || name.isEmpty())
            return;
    } else {
        QStringList names;
        for (const VirtualAlbum &album : existing)
            names << album.name;
        bool ok = false;
        name = QInputDialog::getItem(this, QStringLiteral("Add to Collection"),
                                     QStringLiteral("Collection (type a new name to create one):"),
                                     names, 0, true, &ok).trimmed();
        if (!ok || name.isEmpty())
            return;
    }
    qint64 albumId = -1;
    for (const VirtualAlbum &album : existing) {
        if (album.name == name)
            albumId = album.id;
    }
    if (albumId < 0) {
        const auto created = m_db.createVirtualAlbum(name);
        if (!created) {
            QMessageBox::warning(this, QStringLiteral("Add to Collection"),
                                 QStringLiteral("Could not create the collection. The name may already be in use."));
            return;
        }
        albumId = *created;
    }
    for (const QString &path : paths)
        m_db.addToVirtualAlbum(albumId, path);
    m_status->setText(QStringLiteral("Added %1 to %2").arg(photoCountLabel(paths.size()), name));
}

void MainWindow::removeSelectedFromCollection()
{
    const QStringList paths = selectedPhotoPaths();
    if (paths.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Remove from Collection"),
                                 QStringLiteral("Select one or more photos first."));
        return;
    }
    for (const QString &path : paths)
        m_db.removeFromVirtualAlbum(m_collectionId, path);
    refreshGrid();
}

void MainWindow::favoriteSelected()
{
    const QStringList paths = selectedPhotoPaths();
    if (paths.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Favorite"),
                                 QStringLiteral("Select one or more photos first."));
        return;
    }
    const bool favorite = !allSelectedFavorite();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (const QString &path : paths) {
        if (favorite) {
            m_favorites.insert(path);
            if (m_db.isOpen())
                m_db.addFavorite(path, now);
        } else {
            m_favorites.remove(path);
            if (m_db.isOpen())
                m_db.removeFavorite(path);
        }
    }
    if (m_gridMode == GridMode::Favorites)
        refreshGrid();
    else
        onSelectionChanged();
    m_status->setText(favorite ? QStringLiteral("Added %1 to Favorites").arg(photoCountLabel(paths.size()))
                               : QStringLiteral("Removed %1 from Favorites").arg(photoCountLabel(paths.size())));
}

void MainWindow::moveSelectedToAlbum()
{
    const QStringList paths = selectedPhotoPaths();
    if (paths.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Move to Album"),
                                 QStringLiteral("Select one or more photos first."));
        return;
    }
    if (m_config.libraryPath.isEmpty())
        return;
    QStringList labels;
    QStringList albumPaths;
    labels << QStringLiteral("Photos (root)");
    albumPaths << QString();
    for (const Album &album : Organize::buildAlbums(m_items)) {
        if (album.path.isEmpty())
            continue;
        labels << album.name;
        albumPaths << album.path;
    }
    bool ok = false;
    const QString choice = QInputDialog::getItem(this, QStringLiteral("Move to Album"),
                                                 QStringLiteral("Album:"), labels, 0, false, &ok);
    if (!ok)
        return;
    const QString albumPath = albumPaths.value(labels.indexOf(choice));
    QVector<PhotoItem> photos;
    for (const PhotoItem &item : m_items) {
        if (paths.contains(item.path))
            photos.push_back(item);
    }
    const auto moves = LibraryOps::movePhotosToAlbum(m_config.libraryPath, photos, albumPath);
    if (m_db.isOpen()) {
        for (const auto &move : moves)
            m_db.migratePath(move.first, move.second);
    }
    rescan();
}

void MainWindow::trashSelected()
{
    const QStringList paths = selectedPhotoPaths();
    if (paths.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Delete to Trash"),
                                 QStringLiteral("Select one or more photos first."));
        return;
    }
    if (QMessageBox::question(this, QStringLiteral("Move to trash"),
                              QStringLiteral("Move %1 to the trash? You can restore %2 later.")
                                  .arg(photoCountLabel(paths.size()),
                                       paths.size() == 1 ? QStringLiteral("it") : QStringLiteral("them")))
        != QMessageBox::Yes) {
        return;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    int trashed = 0;
    for (const QString &path : paths) {
        const auto entry = LibraryOps::trashPhoto(m_config.libraryPath, path, now);
        if (!entry)
            continue;
        if (m_db.isOpen())
            m_db.addTrashItem(*entry);
        trashed++;
    }
    rescan();
    m_status->setText(QStringLiteral("Moved %1 to the trash").arg(photoCountLabel(trashed)));
}

void MainWindow::renameAlbum()
{
    if (m_albumPath.isEmpty() || m_config.libraryPath.isEmpty())
        return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("Rename Album"),
                                               QStringLiteral("New name:"), QLineEdit::Normal,
                                               Organize::albumTitle(m_albumPath), &ok).trimmed();
    if (!ok || name.isEmpty())
        return;
    const QString root = QDir::cleanPath(QFileInfo(m_config.libraryPath).absoluteFilePath());
    const QString oldAlbum = m_albumPath;
    const QString newAlbum = oldAlbum.contains(QLatin1Char('/'))
                                 ? oldAlbum.left(oldAlbum.lastIndexOf(QLatin1Char('/')) + 1) + name
                                 : name;
    const QString oldPrefix = QDir(root).filePath(oldAlbum) + QLatin1Char('/');
    const QString newPrefix = QDir(root).filePath(newAlbum) + QLatin1Char('/');
    QStringList oldPaths;
    for (const PhotoItem &item : m_items) {
        if (item.path.startsWith(oldPrefix))
            oldPaths << item.path;
    }
    if (!LibraryOps::renameAlbum(m_config.libraryPath, oldAlbum, name)) {
        QMessageBox::warning(this, QStringLiteral("Rename Album"),
                             QStringLiteral("Could not rename the album. The name may be in use."));
        return;
    }
    if (m_db.isOpen()) {
        for (const QString &path : oldPaths)
            m_db.migratePath(path, newPrefix + path.mid(oldPrefix.size()));
    }
    returnToAlbums();
}

void MainWindow::dissolveAlbum()
{
    if (m_albumPath.isEmpty() || m_config.libraryPath.isEmpty())
        return;
    const QString title = Organize::albumTitle(m_albumPath);
    if (QMessageBox::question(this, QStringLiteral("Dissolve Album"),
                              QStringLiteral("Move all files in \"%1\" to the library root?").arg(title))
        != QMessageBox::Yes) {
        return;
    }
    const auto moves = LibraryOps::dissolveAlbum(m_config.libraryPath, m_albumPath);
    if (m_db.isOpen()) {
        for (const auto &move : moves)
            m_db.migratePath(move.first, move.second);
    }
    returnToAlbums();
}

void MainWindow::deleteAlbum()
{
    if (m_albumPath.isEmpty() || m_config.libraryPath.isEmpty())
        return;
    const QString title = Organize::albumTitle(m_albumPath);
    if (QMessageBox::question(this, QStringLiteral("Delete Album"),
                              QStringLiteral("Move all photos in \"%1\" to the trash and delete the folder?").arg(title))
        != QMessageBox::Yes) {
        return;
    }
    const auto entries = LibraryOps::trashAlbum(m_config.libraryPath, m_albumPath, m_items,
                                                QDateTime::currentMSecsSinceEpoch());
    if (m_db.isOpen()) {
        for (const TrashEntry &entry : entries)
            m_db.addTrashItem(entry);
    }
    returnToAlbums();
}

void MainWindow::refreshAlbumsList()
{
    m_albumList->clear();
    const QVector<Album> albums = Organize::buildAlbums(m_items);
    for (const Album &album : albums) {
        auto *item = new QListWidgetItem(
            QStringLiteral("%1  (%2)").arg(album.name, photoCountLabel(album.photoCount)));
        item->setData(Qt::UserRole, album.path);
        m_albumList->addItem(item);
    }
}

void MainWindow::refreshCollectionsList()
{
    m_collectionList->clear();
    if (!m_db.isOpen())
        return;
    const QMap<qint64, int> counts = m_db.virtualAlbumCounts();
    for (const VirtualAlbum &album : m_db.virtualAlbums()) {
        auto *item = new QListWidgetItem(
            QStringLiteral("%1  (%2)").arg(album.name, photoCountLabel(counts.value(album.id))));
        item->setData(Qt::UserRole, album.id);
        item->setData(Qt::UserRole + 1, album.name);
        m_collectionList->addItem(item);
    }
}

void MainWindow::newCollection()
{
    if (!m_db.isOpen())
        return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("New Collection"),
                                               QStringLiteral("Name:"), QLineEdit::Normal,
                                               QString(), &ok).trimmed();
    if (!ok || name.isEmpty())
        return;
    if (!m_db.createVirtualAlbum(name))
        QMessageBox::warning(this, QStringLiteral("New Collection"),
                             QStringLiteral("Could not create the collection. The name may already be in use."));
    refreshCollectionsList();
}

void MainWindow::renameCollection()
{
    QListWidgetItem *item = m_collectionList->currentItem();
    if (!item) {
        QMessageBox::information(this, QStringLiteral("Rename Collection"),
                                 QStringLiteral("Select a collection first."));
        return;
    }
    const qint64 id = item->data(Qt::UserRole).toLongLong();
    bool ok = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("Rename Collection"),
                                               QStringLiteral("Name:"), QLineEdit::Normal,
                                               item->data(Qt::UserRole + 1).toString(), &ok).trimmed();
    if (!ok || name.isEmpty())
        return;
    if (!m_db.renameVirtualAlbum(id, name))
        QMessageBox::warning(this, QStringLiteral("Rename Collection"),
                             QStringLiteral("Could not rename the collection. The name may already be in use."));
    refreshCollectionsList();
}

void MainWindow::deleteCollection()
{
    QListWidgetItem *item = m_collectionList->currentItem();
    if (!item) {
        QMessageBox::information(this, QStringLiteral("Delete Collection"),
                                 QStringLiteral("Select a collection first."));
        return;
    }
    const QString name = item->data(Qt::UserRole + 1).toString();
    if (QMessageBox::question(this, QStringLiteral("Delete Collection"),
                              QStringLiteral("Delete the collection \"%1\"? Photos stay in the library.").arg(name))
        != QMessageBox::Yes) {
        return;
    }
    m_db.deleteVirtualAlbum(item->data(Qt::UserRole).toLongLong());
    refreshCollectionsList();
}

void MainWindow::refreshTrashList()
{
    m_trashItems = m_db.isOpen() ? m_db.trashItems() : QVector<TrashEntry>();
    m_trashList->clear();
    for (int i = 0; i < m_trashItems.size(); i++) {
        const TrashEntry &entry = m_trashItems[i];
        const QFileInfo original(entry.originalPath);
        auto *item = new QListWidgetItem(
            QStringLiteral("%1 — from %2 — deleted %3")
                .arg(original.fileName(), original.absolutePath(),
                     QDateTime::fromMSecsSinceEpoch(entry.deletedAt).toString(QStringLiteral("yyyy-MM-dd HH:mm"))));
        item->setData(Qt::UserRole, i);
        m_trashList->addItem(item);
    }
}

void MainWindow::restoreSelectedTrash()
{
    QListWidgetItem *item = m_trashList->currentItem();
    if (!item) {
        QMessageBox::information(this, QStringLiteral("Restore"),
                                 QStringLiteral("Select an item in the trash first."));
        return;
    }
    const int index = item->data(Qt::UserRole).toInt();
    if (index < 0 || index >= m_trashItems.size())
        return;
    const TrashEntry entry = m_trashItems[index];
    const auto restored = LibraryOps::restoreTrashItem(entry);
    if (!restored) {
        QMessageBox::warning(this, QStringLiteral("Restore"),
                             QStringLiteral("Could not restore the file."));
        return;
    }
    if (m_db.isOpen()) {
        if (*restored != entry.originalPath)
            m_db.migratePath(entry.originalPath, *restored);
        m_db.removeTrashItem(entry.trashedPath);
    }
    refreshTrashList();
    rescan();
}

void MainWindow::emptyTrash()
{
    if (m_trashItems.isEmpty())
        return;
    if (QMessageBox::question(this, QStringLiteral("Empty Trash"),
                              QStringLiteral("Delete all %1 files in the trash permanently?").arg(m_trashItems.size()))
        != QMessageBox::Yes) {
        return;
    }
    const QStringList originals = LibraryOps::removeTrashFiles(m_trashItems);
    if (m_db.isOpen()) {
        m_db.clearTrash();
        if (!originals.isEmpty())
            m_db.removeMissingPaths(originals);
    }
    if (m_config.isConfigured)
        QDir(QDir(m_config.libraryPath).filePath(QStringLiteral(".trash"))).removeRecursively();
    refreshTrashList();
    rescan();
}

void MainWindow::scheduleThumbnails()
{
    auto generation = m_generation;
    if (!generation || m_displayed.isEmpty())
        return;
    const QString cacheDir = AppPaths::thumbnailsDir();
    ThumbnailCache cache(cacheDir);
    QPointer<MainWindow> self(this);
    const int zoomSize = kZoomSizes[qBound(0, m_zoom->value(), 3)];

    for (int i = 0; i < m_displayed.size(); i++) {
        const PhotoItem item = m_displayed[i];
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
            if (!self)
                return;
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
    if (index < 0 || index >= m_displayed.size())
        return;
    ViewerDialog viewer(m_displayed, index, m_config.libraryPath, &m_db, this);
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
    if (!m_dbError.isEmpty()) {
        m_status->setText(QStringLiteral("Database error: %1").arg(m_dbError));
        return;
    }
    if (m_items.isEmpty()) {
        m_status->setText(QStringLiteral("No photos found."));
        return;
    }
    const bool searching = m_gridMode == GridMode::All && !m_searchEdit->text().trimmed().isEmpty();
    if (m_pages->currentIndex() == 0 && (m_gridMode != GridMode::All || searching)) {
        const QString count = m_displayed.size() == 1
                                  ? QStringLiteral("1 item")
                                  : QStringLiteral("%1 items").arg(m_displayed.size());
        m_status->setText(QStringLiteral("%1 in %2 · %3")
                              .arg(count, m_viewTitle->text(), m_config.libraryPath));
    } else {
        m_status->setText(QStringLiteral("%1 items · %2").arg(m_items.size()).arg(m_config.libraryPath));
    }
}
