#include "mainwindow.h"

#include "apppaths.h"
#include "duplicates.h"
#include "gps.h"
#include "gridlayout.h"
#include "librarymodel.h"
#include "mediatypes.h"
#include "report.h"
#include "shortcuts.h"
#include "theme.h"
#include "transfer.h"
#include "libraryops.h"
#include "organize.h"
#include "photogridview.h"
#include "thumbnails.h"
#include "viewerwidget.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QColor>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QElapsedTimer>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QHBoxLayout>
#include <QHash>
#include <QIcon>
#include <QImage>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QRunnable>
#include <QSlider>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTabBar>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>
#include <algorithm>
#include <functional>

namespace {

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

QString sizeLabel(qint64 bytes)
{
    if (bytes < 1024)
        return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024 * 1024)
        return QStringLiteral("%1 KB").arg(bytes / 1024.0, 0, 'f', 1);
    if (bytes < 1024LL * 1024 * 1024)
        return QStringLiteral("%1 MB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 1);
    return QStringLiteral("%1 GB").arg(bytes / (1024.0 * 1024.0 * 1024.0), 0, 'f', 1);
}

QString duplicateGroupStatus(int groups)
{
    if (groups == 0)
        return QStringLiteral("No duplicates found");
    return groups == 1 ? QStringLiteral("Found 1 group of duplicates")
                       : QStringLiteral("Found %1 groups of duplicates").arg(groups);
}

QWidget *makeListPage(QWidget *parent, QListWidget *&list, const QString &hint,
                      const QVector<QPair<QString, std::function<void()>>> &buttons,
                      QPushButton **layoutButton = nullptr)
{
    auto *page = new QWidget(parent);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(16, 14, 16, 16);
    layout->setSpacing(10);
    auto *topRow = new QHBoxLayout();
    topRow->setSpacing(8);
    auto *hintLabel = new QLabel(hint, page);
    hintLabel->setProperty("hint", true);
    hintLabel->setWordWrap(true);
    topRow->addWidget(hintLabel, 1);
    if (layoutButton) {
        auto *button = new QPushButton(QStringLiteral("Layout: List"), page);
        button->setFocusPolicy(Qt::NoFocus);
        topRow->addWidget(button);
        *layoutButton = button;
    }
    layout->addLayout(topRow);
    list = new QListWidget(page);
    layout->addWidget(list, 1);
    auto *row = new QHBoxLayout();
    row->setSpacing(8);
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

QIcon placeholderCoverIcon(const QString &glyph)
{
    QPixmap pm(160, 120);
    pm.fill(Qt::transparent);
    QPainter painter(&pm);
    painter.setRenderHint(QPainter::Antialiasing);
    const Theme::Colors &c = Theme::colors();
    QPainterPath path;
    path.addRoundedRect(QRectF(0.5, 0.5, 159.0, 119.0), 12.0, 12.0);
    painter.fillPath(path, c.surfaceAlt);
    QFont font = painter.font();
    font.setPointSizeF(28.0);
    font.setBold(true);
    painter.setFont(font);
    painter.setPen(c.accent);
    painter.drawText(pm.rect(), Qt::AlignCenter, glyph);
    return QIcon(pm);
}

QIcon coverIconFromImage(const QImage &image)
{
    if (image.isNull())
        return {};
    const QSize target(160, 120);
    const QImage scaled = image.scaled(target, Qt::KeepAspectRatioByExpanding,
                                       Qt::SmoothTransformation);
    const QRect crop((scaled.width() - target.width()) / 2,
                     (scaled.height() - target.height()) / 2, target.width(), target.height());
    const QPixmap source = QPixmap::fromImage(scaled.copy(crop));
    QPixmap rounded(target);
    rounded.fill(Qt::transparent);
    QPainter painter(&rounded);
    painter.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addRoundedRect(QRectF(0.5, 0.5, 159.0, 119.0), 12.0, 12.0);
    painter.setClipPath(path);
    painter.drawPixmap(0, 0, source);
    return QIcon(rounded);
}
} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
      m_diagnostics(AppPaths::dataDir()),
      m_config(AppPaths::configFile()),
      m_thumbPool()
{
    setWindowTitle(QStringLiteral("PortaGallery"));
    resize(1100, 750);
    m_thumbPool.setMaxThreadCount(3);
    m_workPool.setMaxThreadCount(1);
    m_diagnostics.start();
    m_diagnostics.log(QStringLiteral("APP start version=2.0.0"));

    m_config.load();
    if (!m_db.open(AppPaths::databaseFile()))
        m_dbError = m_db.lastError();
    if (!m_nativeCache.open(AppPaths::nativeCacheFile()))
        m_diagnostics.log(QStringLiteral("CACHE open failed error=%1").arg(m_nativeCache.lastError()));
    m_model = new LibraryModel(&m_db, {}, this, &m_nativeCache);

    auto *central = new QWidget(this);
    auto *rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    auto *topBar = new QWidget(central);
    auto *topBarLayout = new QHBoxLayout(topBar);
    topBarLayout->setContentsMargins(16, 8, 16, 2);
    topBarLayout->setSpacing(10);
    auto *brand = new QLabel(QStringLiteral("PortaGallery"), topBar);
    brand->setObjectName(QStringLiteral("brandLabel"));
    topBarLayout->addWidget(brand);

    m_tabs = new QTabBar(topBar);
    m_tabs->setObjectName(QStringLiteral("mainTabs"));
    m_tabs->setDrawBase(false);
    m_tabs->setExpanding(false);
    m_tabs->setUsesScrollButtons(false);
    m_tabs->addTab(QStringLiteral("Photos"));
    m_tabs->addTab(QStringLiteral("Albums"));
    m_tabs->addTab(QStringLiteral("Collections"));
    m_tabs->addTab(QStringLiteral("Favorites"));
    m_tabs->addTab(QStringLiteral("Trash"));
    m_tabs->addTab(QStringLiteral("Duplicates"));
    m_tabs->addTab(QStringLiteral("Map"));
    m_tabs->addTab(QStringLiteral("Settings"));
    topBarLayout->addWidget(m_tabs, 1);
    rootLayout->addWidget(topBar);

    m_driveBanner = new QPushButton(QStringLiteral("Storage drive not connected. Click to retry."), central);
    m_driveBanner->setObjectName(QStringLiteral("driveBanner"));
    m_driveBanner->setFocusPolicy(Qt::NoFocus);
    m_driveBanner->setVisible(false);
    rootLayout->addWidget(m_driveBanner);

    m_pages = new QStackedWidget(central);
    rootLayout->addWidget(m_pages, 1);

    // Page 0: photo grid (all photos, album detail, or collection detail).
    auto *gridPage = new QWidget(central);
    auto *gridLayout = new QVBoxLayout(gridPage);
    gridLayout->setContentsMargins(16, 10, 16, 10);
    gridLayout->setSpacing(10);
    auto *header = new QHBoxLayout();
    header->setSpacing(8);
    m_backButton = new QPushButton(QStringLiteral("← Back"), gridPage);
    m_backButton->setFocusPolicy(Qt::NoFocus);
    m_backButton->setProperty("flat", true);
    m_backButton->setVisible(false);
    m_viewTitle = new QLabel(gridPage);
    m_viewTitle->setObjectName(QStringLiteral("pageTitle"));
    m_contextAction = new QPushButton(QStringLiteral("Add to Collection..."), gridPage);
    m_contextAction->setFocusPolicy(Qt::NoFocus);
    header->addWidget(m_backButton);
    header->addWidget(m_viewTitle);
    header->addStretch(1);
    header->addWidget(m_contextAction);
    gridLayout->addLayout(header);

    auto *tools = new QHBoxLayout();
    tools->setSpacing(8);
    m_searchEdit = new QLineEdit(gridPage);
    m_searchEdit->setPlaceholderText(QStringLiteral("Search photos..."));
    m_searchEdit->setClearButtonEnabled(true);
    m_searchEdit->setMaximumWidth(280);
    m_searchEdit->installEventFilter(this);
    tools->addWidget(m_searchEdit);
    m_selectAllButton = new QPushButton(QStringLiteral("Select All"), gridPage);
    m_selectAllButton->setFocusPolicy(Qt::NoFocus);
    m_selectAllButton->setToolTip(QStringLiteral("Select all photos (Ctrl+A)"));
    tools->addWidget(m_selectAllButton);
    tools->addStretch(1);
    m_albumRenameButton = new QPushButton(QStringLiteral("Rename Album..."), gridPage);
    m_albumDissolveButton = new QPushButton(QStringLiteral("Dissolve Album"), gridPage);
    m_albumDeleteButton = new QPushButton(QStringLiteral("Delete Album and Photos"), gridPage);
    m_albumDeleteButton->setProperty("danger", true);
    for (QPushButton *button : {m_albumRenameButton, m_albumDissolveButton, m_albumDeleteButton}) {
        button->setFocusPolicy(Qt::NoFocus);
        tools->addWidget(button);
    }
    gridLayout->addLayout(tools);

    auto *selectionRow = new QHBoxLayout();
    selectionRow->setSpacing(8);
    m_selectionLabel = new QLabel(gridPage);
    m_selectionLabel->setObjectName(QStringLiteral("selectionCount"));
    m_favoriteSelectedButton = new QPushButton(QStringLiteral("Favorite Selected"), gridPage);
    m_moveSelectedButton = new QPushButton(QStringLiteral("Move to Album..."), gridPage);
    m_exportSelectedButton = new QPushButton(QStringLiteral("Export Selected..."), gridPage);
    m_trashSelectedButton = new QPushButton(QStringLiteral("Delete to Trash"), gridPage);
    m_clearSelectionButton = new QPushButton(QStringLiteral("Clear Selection"), gridPage);
    m_trashSelectedButton->setProperty("danger", true);
    m_trashSelectedButton->setToolTip(QStringLiteral("Move selected photos to trash (Delete)"));
    m_clearSelectionButton->setToolTip(QStringLiteral("Clear selection (Esc)"));
    selectionRow->addWidget(m_selectionLabel);
    for (QPushButton *button : {m_favoriteSelectedButton, m_moveSelectedButton,
                                m_exportSelectedButton, m_trashSelectedButton,
                                m_clearSelectionButton}) {
        button->setFocusPolicy(Qt::NoFocus);
        selectionRow->addWidget(button);
    }
    selectionRow->addStretch(1);
    for (QWidget *widget : {static_cast<QWidget *>(m_selectionLabel),
                            static_cast<QWidget *>(m_favoriteSelectedButton),
                            static_cast<QWidget *>(m_moveSelectedButton),
                            static_cast<QWidget *>(m_exportSelectedButton),
                            static_cast<QWidget *>(m_trashSelectedButton),
                            static_cast<QWidget *>(m_clearSelectionButton)}) {
        widget->setVisible(false);
    }
    gridLayout->addLayout(selectionRow);

    m_grid = new PhotoGridWidget(gridPage);
    gridLayout->addWidget(m_grid, 1);

    auto *zoomRow = new QWidget(gridPage);
    auto *zoomLayout = new QHBoxLayout(zoomRow);
    zoomLayout->setContentsMargins(0, 2, 0, 0);
    zoomLayout->setSpacing(6);
    m_sortButton = new QPushButton(zoomRow);
    m_sortButton->setFocusPolicy(Qt::NoFocus);
    auto *sortMenu = new QMenu(m_sortButton);
    auto *sortGroup = new QActionGroup(sortMenu);
    sortGroup->setExclusive(true);
    for (SortField field : {SortField::Name, SortField::DateModified, SortField::DateTaken,
                            SortField::Size}) {
        for (SortOrder order : {SortOrder::Ascending, SortOrder::Descending}) {
            const SortMode mode{field, order};
            QAction *action = sortMenu->addAction(mode.label());
            action->setCheckable(true);
            action->setChecked(mode == m_sortMode);
            sortGroup->addAction(action);
            connect(action, &QAction::triggered, this, [this, mode] { selectSortMode(mode); });
        }
    }
    m_sortButton->setMenu(sortMenu);
    updateSortButton();
    zoomLayout->addWidget(m_sortButton);
    zoomLayout->addSpacing(8);
    auto *zoomLabel = new QLabel(QStringLiteral("Zoom"), zoomRow);
    zoomLabel->setProperty("muted", true);
    zoomLayout->addWidget(zoomLabel);
    m_zoom = new QSlider(Qt::Horizontal, zoomRow);
    m_zoom->setRange(ZoomLevels::Min, ZoomLevels::Max);
    m_zoom->setValue(ZoomLevels::Default);
    m_zoom->setMaximumWidth(180);
    zoomLayout->addWidget(m_zoom);
    zoomLayout->addStretch(1);
    gridLayout->addWidget(zoomRow);
    m_pages->addWidget(gridPage);

    // Page 1: folder albums.
    m_pages->addWidget(makeListPage(
        central, m_albumList, QStringLiteral("Folder albums. Double-click an album to open it."), {},
        &m_albumLayoutButton));
    // Page 2: virtual collections.
    m_pages->addWidget(makeListPage(
        central, m_collectionList, QStringLiteral("Collections. Double-click a collection to open it."),
        {{QStringLiteral("New Collection"), [this] { newCollection(); }},
         {QStringLiteral("Rename"), [this] { renameCollection(); }},
         {QStringLiteral("Delete"), [this] { deleteCollection(); }},
         {QStringLiteral("Open"), [this] { onCollectionActivated(m_collectionList->currentItem()); }}},
        &m_collectionLayoutButton));
    auto attachLayoutMenu = [this](QPushButton *button, bool album) {
        auto *menu = new QMenu(button);
        auto *group = new QActionGroup(menu);
        group->setExclusive(true);
        QAction *listAction = menu->addAction(QStringLiteral("List"));
        QAction *gridAction = menu->addAction(QStringLiteral("Grid"));
        for (QAction *action : {listAction, gridAction}) {
            action->setCheckable(true);
            group->addAction(action);
        }
        button->setMenu(menu);
        if (album) {
            m_albumListAction = listAction;
            m_albumGridAction = gridAction;
            connect(listAction, &QAction::triggered, this,
                    [this] { setAlbumLayout(QStringLiteral("list")); });
            connect(gridAction, &QAction::triggered, this,
                    [this] { setAlbumLayout(QStringLiteral("grid")); });
        } else {
            m_collectionListAction = listAction;
            m_collectionGridAction = gridAction;
            connect(listAction, &QAction::triggered, this,
                    [this] { setCollectionLayout(QStringLiteral("list")); });
            connect(gridAction, &QAction::triggered, this,
                    [this] { setCollectionLayout(QStringLiteral("grid")); });
        }
    };
    attachLayoutMenu(m_albumLayoutButton, true);
    attachLayoutMenu(m_collectionLayoutButton, false);
    // Page 3: trash.
    m_pages->addWidget(makeListPage(
        central, m_trashList, QStringLiteral("Trash. Restored files go back to their original folder."),
        {{QStringLiteral("Restore"), [this] { restoreSelectedTrash(); }},
         {QStringLiteral("Empty Trash"), [this] { emptyTrash(); }}}));
    // Page 4: duplicates.
    {
        auto *page = new QWidget(central);
        auto *layout = new QVBoxLayout(page);
        layout->setContentsMargins(16, 14, 16, 16);
        layout->setSpacing(10);
        auto *dupHint = new QLabel(QStringLiteral("Duplicate photos. Photos with the same size, start, and end are grouped. The first copy in each group stays unchecked."), page);
        dupHint->setProperty("hint", true);
        dupHint->setWordWrap(true);
        layout->addWidget(dupHint);
        m_duplicatesStatus = new QLabel(page);
        m_duplicatesStatus->setProperty("muted", true);
        layout->addWidget(m_duplicatesStatus);
        m_duplicatesList = new QListWidget(page);
        layout->addWidget(m_duplicatesList, 1);
        auto *row = new QHBoxLayout();
        row->setSpacing(8);
        m_duplicatesRescanButton = new QPushButton(QStringLiteral("Rescan"), page);
        m_duplicatesTrashButton = new QPushButton(QStringLiteral("Move Selected to Trash"), page);
        m_duplicatesRescanButton->setFocusPolicy(Qt::NoFocus);
        m_duplicatesTrashButton->setFocusPolicy(Qt::NoFocus);
        m_duplicatesTrashButton->setProperty("danger", true);
        row->addWidget(m_duplicatesRescanButton);
        row->addWidget(m_duplicatesTrashButton);
        row->addStretch(1);
        layout->addLayout(row);
        m_pages->addWidget(page);
    }
    // Page 5: map.
    {
        auto *page = new QWidget(central);
        auto *layout = new QVBoxLayout(page);
        layout->setContentsMargins(16, 14, 16, 16);
        layout->setSpacing(10);
        auto *row = new QHBoxLayout();
        row->setSpacing(8);
        m_mapRescanButton = new QPushButton(QStringLiteral("Rescan"), page);
        m_mapRescanButton->setFocusPolicy(Qt::NoFocus);
        m_mapStatus = new QLabel(page);
        m_mapStatus->setProperty("muted", true);
        row->addWidget(m_mapRescanButton);
        row->addWidget(m_mapStatus, 1);
        layout->addLayout(row);
        m_mapView = new MapView(page);
        m_mapView->setVisible(false);
        layout->addWidget(m_mapView, 1);
        m_mapEmpty = new QLabel(QStringLiteral("No photos with location data"), page);
        m_mapEmpty->setAlignment(Qt::AlignCenter);
        m_mapEmpty->setProperty("muted", true);
        layout->addWidget(m_mapEmpty, 1);
        m_pages->addWidget(page);
    }
    // Page 6: settings.
    {
        auto *page = new QWidget(central);
        auto *pageLayout = new QVBoxLayout(page);
        pageLayout->setContentsMargins(16, 10, 16, 16);
        auto *scroll = new QScrollArea(page);
        scroll->setWidgetResizable(true);
        auto *content = new QWidget(scroll);
        auto *layout = new QVBoxLayout(content);
        layout->setContentsMargins(0, 0, 10, 12);
        layout->setSpacing(8);
        layout->setAlignment(Qt::AlignTop);
        const auto heading = [&](const QString &text) {
            auto *label = new QLabel(text, content);
            label->setObjectName(QStringLiteral("sectionHeader"));
            layout->addWidget(label);
        };
        const auto addButton = [&](const QString &text, const std::function<void()> &action) {
            auto *button = new QPushButton(text, content);
            button->setFocusPolicy(Qt::NoFocus);
            connect(button, &QPushButton::clicked, this, action);
            layout->addWidget(button);
        };

        heading(QStringLiteral("Appearance"));
        auto *themeRow = new QHBoxLayout();
        auto *themeLabel = new QLabel(QStringLiteral("Theme"), content);
        themeLabel->setMinimumWidth(78);
        m_settingsTheme = new QComboBox(content);
        m_settingsTheme->addItems({QStringLiteral("System"), QStringLiteral("Light"),
                                   QStringLiteral("Dark")});
        m_settingsTheme->setFocusPolicy(Qt::NoFocus);
        connect(m_settingsTheme, &QComboBox::currentIndexChanged, this, &MainWindow::setThemeMode);
        themeRow->addWidget(themeLabel);
        themeRow->addWidget(m_settingsTheme, 1);
        layout->addLayout(themeRow);
        auto *accentRow = new QHBoxLayout();
        auto *accentLabel = new QLabel(QStringLiteral("Accent color"), content);
        accentLabel->setMinimumWidth(78);
        m_settingsAccent = new QComboBox(content);
        m_settingsAccent->addItems({QStringLiteral("Blue"), QStringLiteral("Violet"),
                                    QStringLiteral("Green"), QStringLiteral("Amber")});
        m_settingsAccent->setFocusPolicy(Qt::NoFocus);
        connect(m_settingsAccent, &QComboBox::currentIndexChanged, this, &MainWindow::setAccentColor);
        accentRow->addWidget(accentLabel);
        accentRow->addWidget(m_settingsAccent, 1);
        layout->addLayout(accentRow);

        heading(QStringLiteral("Library"));
        m_settingsPath = new QLabel(content);
        m_settingsPath->setWordWrap(true);
        m_settingsPath->setTextInteractionFlags(Qt::TextSelectableByMouse);
        layout->addWidget(m_settingsPath);
        auto *libraryButtons = new QHBoxLayout();
        auto *changeFolder = new QPushButton(QStringLiteral("Change Folder..."), content);
        changeFolder->setFocusPolicy(Qt::NoFocus);
        connect(changeFolder, &QPushButton::clicked, this, &MainWindow::chooseLibrary);
        libraryButtons->addWidget(changeFolder);
        libraryButtons->addStretch(1);
        layout->addLayout(libraryButtons);

        heading(QStringLiteral("Storage"));
        m_settingsStats = new QLabel(content);
        layout->addWidget(m_settingsStats);

        heading(QStringLiteral("Library options"));
        m_settingsHidden = new QCheckBox(QStringLiteral("Show hidden folders"), content);
        m_settingsHidden->setFocusPolicy(Qt::NoFocus);
        connect(m_settingsHidden, &QCheckBox::toggled, this, &MainWindow::setShowHidden);
        layout->addWidget(m_settingsHidden);
        addButton(QStringLiteral("Backup Report (CSV)..."), [this] { writeBackupReport(); });

        heading(QStringLiteral("Actions"));
        addButton(QStringLiteral("Rescan Library"), [this] { rescan(); });
        addButton(QStringLiteral("Rebuild Thumbnails"), [this] { rebuildThumbnails(); });
        addButton(QStringLiteral("Find Duplicates"), [this] { m_tabs->setCurrentIndex(5); });

        heading(QStringLiteral("Diagnostics"));
        auto *configLabel = new QLabel(QStringLiteral("Config file: %1").arg(AppPaths::configFile()), content);
        configLabel->setWordWrap(true);
        configLabel->setProperty("hint", true);
        configLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        layout->addWidget(configLabel);
        m_settingsLogPath = new QLabel(content);
        m_settingsLogPath->setWordWrap(true);
        m_settingsLogPath->setProperty("hint", true);
        m_settingsLogPath->setTextInteractionFlags(Qt::TextSelectableByMouse);
        layout->addWidget(m_settingsLogPath);
        m_settingsCopyLogButton = new QPushButton(QStringLiteral("Copy Diagnostic Log to Downloads"), content);
        m_settingsCopyLogButton->setFocusPolicy(Qt::NoFocus);
        connect(m_settingsCopyLogButton, &QPushButton::clicked, this, &MainWindow::copyLogToDownloads);
        layout->addWidget(m_settingsCopyLogButton);

        heading(QStringLiteral("About"));
        layout->addWidget(new QLabel(QStringLiteral("Version 2.0.0"), content));
        addButton(QStringLiteral("GitHub Repository"), [] {
            QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/Dirtbeanz/PortaGallery")));
        });

        scroll->setWidget(content);
        pageLayout->addWidget(scroll);
        m_pages->addWidget(page);
    }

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
    m_hiddenAction = library->addAction(QStringLiteral("Show &Hidden Folders"));
    m_hiddenAction->setCheckable(true);
    m_hiddenAction->setChecked(m_config.showHiddenFolders);
    connect(m_hiddenAction, &QAction::toggled, this, &MainWindow::setShowHidden);
    library->addSeparator();
    QAction *quit = library->addAction(QStringLiteral("&Quit"));
    quit->setShortcut(QKeySequence(QStringLiteral("Ctrl+Q")));
    connect(quit, &QAction::triggered, this, &QWidget::close);

    QMenu *photos = menuBar()->addMenu(QStringLiteral("&Photos"));
    QAction *import = photos->addAction(QStringLiteral("&Import Photos..."));
    import->setShortcut(QKeySequence(QStringLiteral("Ctrl+I")));
    connect(import, &QAction::triggered, this, &MainWindow::importPhotos);
    QAction *exportAction = photos->addAction(QStringLiteral("&Export Selected..."));
    exportAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+E")));
    connect(exportAction, &QAction::triggered, this, &MainWindow::exportSelected);
    photos->addSeparator();
    QAction *report = photos->addAction(QStringLiteral("Backup &Report (CSV)..."));
    report->setShortcut(QKeySequence(QStringLiteral("Ctrl+B")));
    connect(report, &QAction::triggered, this, &MainWindow::writeBackupReport);

    QMenu *albumsMenu = menuBar()->addMenu(QStringLiteral("&Albums"));
    QMenu *albumLayoutMenu = albumsMenu->addMenu(QStringLiteral("Album &layout"));
    albumLayoutMenu->addAction(m_albumListAction);
    albumLayoutMenu->addAction(m_albumGridAction);
    QMenu *collectionLayoutMenu = albumsMenu->addMenu(QStringLiteral("&Collection layout"));
    collectionLayoutMenu->addAction(m_collectionListAction);
    collectionLayoutMenu->addAction(m_collectionGridAction);

    connect(m_zoom, &QSlider::valueChanged, this, &MainWindow::applyZoom);
    connect(m_tabs, &QTabBar::currentChanged, this, &MainWindow::onTabChanged);
    connect(m_grid, &PhotoGridWidget::photoActivated, this, &MainWindow::onGridPhotoActivated);
    connect(m_grid, &PhotoGridWidget::visiblePhotosChanged, this,
            &MainWindow::onVisiblePhotosChanged);
    connect(m_backButton, &QPushButton::clicked, this, &MainWindow::onBack);
    connect(m_contextAction, &QPushButton::clicked, this, &MainWindow::onContextAction);
    connect(m_searchEdit, &QLineEdit::textChanged, this, &MainWindow::onSearchChanged);
    connect(m_grid, &PhotoGridWidget::selectionChanged, this, &MainWindow::onSelectionChanged);
    connect(m_selectAllButton, &QPushButton::clicked, this, [this] {
        if (m_grid)
            m_grid->selectAll();
    });
    connect(m_clearSelectionButton, &QPushButton::clicked, this, [this] {
        if (m_grid)
            m_grid->clearSelection();
    });
    connect(m_favoriteSelectedButton, &QPushButton::clicked, this, &MainWindow::favoriteSelected);
    connect(m_moveSelectedButton, &QPushButton::clicked, this, &MainWindow::moveSelectedToAlbum);
    connect(m_exportSelectedButton, &QPushButton::clicked, this, &MainWindow::exportSelected);
    connect(m_trashSelectedButton, &QPushButton::clicked, this, &MainWindow::trashSelected);
    connect(m_grid, &PhotoGridWidget::trashRequested, this, &MainWindow::trashSelected);
    connect(m_albumRenameButton, &QPushButton::clicked, this, &MainWindow::renameAlbum);
    connect(m_albumDissolveButton, &QPushButton::clicked, this, &MainWindow::dissolveAlbum);
    connect(m_albumDeleteButton, &QPushButton::clicked, this, &MainWindow::deleteAlbum);
    connect(m_duplicatesRescanButton, &QPushButton::clicked, this, &MainWindow::scanDuplicates);
    connect(m_duplicatesTrashButton, &QPushButton::clicked, this, &MainWindow::trashSelectedDuplicates);
    connect(m_duplicatesList, &QListWidget::itemChanged, this, &MainWindow::updateDuplicateSelection);
    connect(m_albumList, &QListWidget::itemDoubleClicked, this, &MainWindow::onAlbumActivated);
    connect(m_collectionList, &QListWidget::itemDoubleClicked, this, &MainWindow::onCollectionActivated);
    connect(m_model, &LibraryModel::photosChanged, this, &MainWindow::onPhotosChanged);
    connect(m_model, &LibraryModel::scanningChanged, this, &MainWindow::updateStatus);
    connect(m_driveBanner, &QPushButton::clicked, this, &MainWindow::retryDrive);
    connect(m_mapView, &MapView::photoActivated, this, &MainWindow::onMapPhotoActivated);
    connect(m_mapView, &MapView::visiblePhotosChanged, this, &MainWindow::onMapVisiblePhotosChanged);
    connect(m_mapRescanButton, &QPushButton::clicked, this, &MainWindow::scanMap);
    connect(Theme::notifier(), &Theme::Notifier::changed, this, [this] { applyThemeToWidgets(); });

    m_driveTimer = new QTimer(this);
    m_driveTimer->setInterval(2000);
    connect(m_driveTimer, &QTimer::timeout, this, &MainWindow::onDriveTick);
    m_driveTimer->start();

    applyZoom(m_zoom->value());
    updateLayoutActions();
    reloadMetadata();
    updateGridHeader();
    updateStatus();
    if (m_config.hasLibrary()) {
        if (QFileInfo(m_config.libraryPath).isDir()) {
            m_model->loadCachedAndRescan(m_config.libraryPath, m_config.showHiddenFolders);
        } else {
            m_diagnostics.log(QStringLiteral("DRIVE missing path=%1").arg(m_config.libraryPath));
            m_diagnostics.log(QStringLiteral("SCAN skipped (library folder missing) library=%1").arg(m_config.libraryPath));
            setDriveMissing(true);
            m_model->loadCached(m_config.libraryPath);
        }
    }
    refreshSettings();
}

MainWindow::~MainWindow()
{
    if (m_generation)
        m_generation->store(false);
    if (m_duplicateGeneration)
        m_duplicateGeneration->store(false);
    if (m_mapGeneration)
        m_mapGeneration->store(false);
    // Delete the model before m_db so a running scan cannot touch a dead database.
    delete m_model;
    m_model = nullptr;
    m_thumbPool.waitForDone();
    m_workPool.waitForDone();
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
    m_diagnostics.log(QStringLiteral("LIBRARY path=%1").arg(dir));
    m_driveMisses = 0;
    m_pendingGridAnchor.reset();
    setDriveMissing(false);
    rescan();
    refreshSettings();
}

void MainWindow::setShowHidden(bool value)
{
    if (m_hiddenAction && m_hiddenAction->isChecked() != value) {
        const QSignalBlocker blocker(m_hiddenAction);
        m_hiddenAction->setChecked(value);
    }
    if (m_settingsHidden && m_settingsHidden->isChecked() != value) {
        const QSignalBlocker blocker(m_settingsHidden);
        m_settingsHidden->setChecked(value);
    }
    if (!m_config.saveShowHiddenFolders(value)) {
        QMessageBox::warning(this, QStringLiteral("PortaGallery"), m_config.lastError);
        return;
    }
    if (m_config.hasLibrary())
        rescan();
}

void MainWindow::setThemeMode(int index)
{
    const Theme::Mode mode = index == 1 ? Theme::Mode::Light
                           : index == 2 ? Theme::Mode::Dark
                                        : Theme::Mode::System;
    if (!m_config.saveTheme(Theme::modeKey(mode))) {
        QMessageBox::warning(this, QStringLiteral("PortaGallery"), m_config.lastError);
        refreshSettings();
        return;
    }
    m_diagnostics.log(QStringLiteral("THEME mode=%1 accent=%2").arg(m_config.theme, m_config.accentColor));
    Theme::setMode(mode);
}

void MainWindow::setAccentColor(int index)
{
    const Theme::Accent accent = index == 1 ? Theme::Accent::Violet
                               : index == 2 ? Theme::Accent::Green
                               : index == 3 ? Theme::Accent::Amber
                                            : Theme::Accent::Blue;
    if (!m_config.saveAccentColor(Theme::accentKey(accent))) {
        QMessageBox::warning(this, QStringLiteral("PortaGallery"), m_config.lastError);
        refreshSettings();
        return;
    }
    m_diagnostics.log(QStringLiteral("THEME mode=%1 accent=%2").arg(m_config.theme, m_config.accentColor));
    Theme::setAccent(accent);
}

void MainWindow::applyThemeToWidgets()
{
    if (m_grid)
        m_grid->refreshTheme();
    if (m_mapView)
        m_mapView->update();
}

void MainWindow::rescan()
{
    if (m_generation)
        m_generation->store(false);
    if (!m_config.hasLibrary()) {
        updateStatus();
        return;
    }
    if (!QFileInfo(m_config.libraryPath).isDir()) {
        m_diagnostics.log(QStringLiteral("SCAN skipped (library folder missing) library=%1").arg(m_config.libraryPath));
        setDriveMissing(true);
        updateStatus();
        refreshSettings();
        return;
    }
    setDriveMissing(false);
    m_pendingGridAnchor = m_grid ? m_grid->captureAnchor() : std::nullopt;
    m_generation = std::make_shared<std::atomic_bool>(true);
    m_thumbPool.clear();
    m_grid->clear();
    m_items.clear();
    m_displayed.clear();
    m_model->rescan(m_config.libraryPath, m_config.showHiddenFolders);
}

void MainWindow::reloadMetadata()
{
    m_favorites.clear();
    m_notes.clear();
    m_rotations.clear();
    if (!m_db.isOpen())
        return;
    for (const QString &path : m_db.favoritePaths())
        m_favorites.insert(path);
    m_notes = m_db.allNotes();
    m_rotations = m_db.rotationOverrides();
}

void MainWindow::onPhotosChanged(const QVector<PhotoItem> &photos)
{
    m_items = photos;
    if (m_model->isScanning()) {
        m_cacheCount = photos.size();
    } else if (!m_driveMissing && !m_config.libraryPath.isEmpty()) {
        m_diagnostics.recordScanSummary(m_config.libraryPath, photos.size(), m_cacheCount, 0);
    }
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
    } else if (page == 3) {
        refreshTrashList();
    } else if (page == 6) {
        refreshSettings();
    }
    updateStatus();
}

void MainWindow::refreshGrid()
{
    QVector<PhotoItem> base;
    if (m_gridMode == GridMode::All) {
        base = Organize::searchPhotos(m_items, m_notes, m_searchEdit->text());
    } else if (m_gridMode == GridMode::Album) {
        base = Organize::albumPhotos(m_items, m_albumPath);
    } else if (m_gridMode == GridMode::Collection) {
        const QStringList paths = m_db.isOpen() ? m_db.virtualAlbumItems(m_collectionId) : QStringList();
        base = Organize::collectionPhotos(m_items, paths);
    } else {
        base = Organize::favoritePhotos(m_items, m_favorites);
    }
    const QVector<PhotoItem> sorted = PhotoSorter::sort(base, m_sortMode);
    QVector<DateSection> sections;
    if (m_gridMode == GridMode::Favorites) {
        if (!sorted.isEmpty())
            sections.push_back({QStringLiteral("Favorites"), sorted});
    } else {
        sections = DateGrouper::buildSections(sorted, m_sortMode, m_zoom->value());
    }
    showGrid(sections);
    m_gridGroupLevel = DateGrouper::groupLevel(m_zoom->value());
}

void MainWindow::onSearchChanged(const QString &)
{
    if (m_gridMode == GridMode::All)
        refreshGrid();
}

void MainWindow::focusSearch()
{
    if (!m_searchEdit)
        return;
    if (m_tabs && m_tabs->currentIndex() != 0)
        m_tabs->setCurrentIndex(0);
    if (m_gridMode != GridMode::All || m_pages->currentIndex() != 0) {
        m_gridMode = GridMode::All;
        m_albumPath.clear();
        m_collectionId = -1;
        m_collectionName.clear();
        m_pages->setCurrentIndex(0);
        updateGridHeader();
        refreshGrid();
    }
    m_searchEdit->setFocus(Qt::ShortcutFocusReason);
    m_searchEdit->selectAll();
}

void MainWindow::closeSearch()
{
    if (!m_searchEdit)
        return;
    if (!m_searchEdit->text().isEmpty()) {
        const QSignalBlocker blocker(m_searchEdit);
        m_searchEdit->clear();
    }
    if (m_gridMode == GridMode::All)
        refreshGrid();
    if (m_grid)
        m_grid->focusGrid();
}

bool MainWindow::handleShortcut(QKeyEvent *event)
{
    Shortcuts::Context context;
    context.textInputFocused = qobject_cast<QLineEdit *>(QApplication::focusWidget()) != nullptr;
    context.gridVisible = m_pages && m_pages->currentIndex() == 0;
    context.searchActive =
        m_searchEdit && (m_searchEdit->hasFocus() || !m_searchEdit->text().isEmpty());
    context.selectionActive = m_grid && m_grid->selectedCount() > 0;
    const Shortcuts::Result result =
        Shortcuts::resolve(event->key(), event->modifiers(), context);
    switch (result.action) {
    case Shortcuts::Action::FocusSearch:
        focusSearch();
        return true;
    case Shortcuts::Action::CloseSearch:
        closeSearch();
        return true;
    case Shortcuts::Action::ZoomIn:
    case Shortcuts::Action::ZoomOut:
    case Shortcuts::Action::SetZoom:
        if (m_zoom)
            m_zoom->setValue(Shortcuts::zoomLevelAfter(result, m_zoom->value()));
        return true;
    case Shortcuts::Action::SelectAll:
        if (m_grid) {
            m_grid->selectAll();
            m_grid->focusGrid();
        }
        return true;
    case Shortcuts::Action::ClearSelection:
        if (m_grid)
            m_grid->clearSelection();
        return true;
    case Shortcuts::Action::TrashSelected:
        trashSelected();
        return true;
    case Shortcuts::Action::None:
        break;
    }
    return false;
}

void MainWindow::keyPressEvent(QKeyEvent *event)
{
    if (handleShortcut(event)) {
        event->accept();
        return;
    }
    QMainWindow::keyPressEvent(event);
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_searchEdit && event->type() == QEvent::KeyPress) {
        auto *keyEvent = static_cast<QKeyEvent *>(event);
        if (handleShortcut(keyEvent)) {
            keyEvent->accept();
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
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
    const int count = m_grid ? m_grid->selectedCount() : 0;
    if (m_selectionLabel) {
        m_selectionLabel->setText(count == 1
                                       ? QStringLiteral("1 selected")
                                       : QStringLiteral("%1 selected").arg(count));
    }
    m_favoriteSelectedButton->setText(allSelectedFavorite() ? QStringLiteral("Unfavorite Selected")
                                                             : QStringLiteral("Favorite Selected"));
    updateSelectionActions();
}

void MainWindow::updateSelectionActions()
{
    const bool hasSelection = m_grid && m_grid->selectedCount() > 0;
    if (m_selectionLabel)
        m_selectionLabel->setVisible(hasSelection);
    m_favoriteSelectedButton->setVisible(hasSelection);
    m_moveSelectedButton->setVisible(hasSelection);
    m_exportSelectedButton->setVisible(hasSelection);
    m_trashSelectedButton->setVisible(hasSelection);
    m_clearSelectionButton->setVisible(hasSelection);
    m_contextAction->setVisible(hasSelection);
    if (m_selectAllButton) {
        m_selectAllButton->setVisible(m_pages && m_pages->currentIndex() == 0 && m_grid &&
                                      m_grid->selectedCount() < m_displayed.size());
    }
}

void MainWindow::returnToAlbums()
{
    m_pendingGridAnchor.reset();
    m_gridMode = GridMode::All;
    m_albumPath.clear();
    m_pages->setCurrentIndex(1);
    updateGridHeader();
    rescan();
}

void MainWindow::showGrid(const QVector<DateSection> &sections)
{
    if (m_generation)
        m_generation->store(false);
    m_generation = std::make_shared<std::atomic_bool>(true);
    m_thumbPool.clear();
    m_pendingThumbKeys.clear();
    m_failedThumbKeys.clear();
    m_displayed.clear();
    for (const DateSection &section : sections)
        m_displayed += section.photos;
    std::optional<ZoomAnchor> anchor = m_pendingGridAnchor;
    m_pendingGridAnchor.reset();
    if (!anchor)
        anchor = m_grid->captureAnchor();
    m_grid->setContent(sections, m_rotations, anchor, m_zoom->value());
    updateStatus();
}

void MainWindow::onVisiblePhotosChanged(const QVector<PhotoItem> &photos)
{
    scheduleThumbnails(photos);
}

void MainWindow::onTabChanged(int index)
{
    m_pendingGridAnchor.reset();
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
    } else if (index == 4) {
        m_pages->setCurrentIndex(3);
        refreshTrashList();
    } else if (index == 5) {
        m_pages->setCurrentIndex(4);
        scanDuplicates();
    } else if (index == 6) {
        m_pages->setCurrentIndex(5);
        scanMap();
    } else {
        m_pages->setCurrentIndex(6);
        refreshSettings();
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
    m_pendingGridAnchor.reset();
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
    m_pendingGridAnchor.reset();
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
    updateSelectionActions();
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
    return m_grid ? m_grid->selectedPaths() : QStringList();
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

void MainWindow::scanDuplicates()
{
    if (m_duplicateGeneration)
        m_duplicateGeneration->store(false);
    m_duplicateGeneration = std::make_shared<std::atomic_bool>(true);
    auto generation = m_duplicateGeneration;
    m_duplicateScanning = true;
    m_duplicateGroups.clear();
    m_duplicateSelected.clear();
    populateDuplicatesList();
    m_duplicatesStatus->setText(QStringLiteral("Grouping files by size..."));
    m_duplicatesRescanButton->setEnabled(false);

    const QVector<PhotoItem> photos = m_items;
    const QString sigKind = QStringLiteral("signature");
    const QHash<QString, NativeCacheEntry> cached =
        m_nativeCache.isOpen() ? m_nativeCache.load(sigKind) : QHash<QString, NativeCacheEntry>();
    QPointer<MainWindow> self(this);
    auto work = [self, generation, photos, cached, sigKind] {
        auto sigRows = std::make_shared<QVector<QPair<QString, NativeCacheEntry>>>();
        auto lookup = [&cached](const PhotoItem &item) -> std::optional<QString> {
            const auto it = cached.constFind(item.path);
            if (it == cached.cend() || it->sizeBytes != item.sizeBytes ||
                it->modifiedAt != item.modifiedAtMs || it->value.isEmpty()) {
                return std::nullopt;
            }
            return it->value;
        };
        auto store = [sigRows](const PhotoItem &item, const QString &sig) {
            NativeCacheEntry entry;
            entry.sizeBytes = item.sizeBytes;
            entry.modifiedAt = item.modifiedAtMs;
            entry.value = sig;
            sigRows->push_back({item.path, entry});
        };
        const auto groups = DuplicateFinder::findDuplicates(
            photos,
            [self, generation](int scanned, int total) {
                if (!self || !generation->load())
                    return;
                if (scanned != total && scanned > 1 && total > 20 &&
                    scanned % qMax(1, total / 20) != 0) {
                    return;
                }
                QMetaObject::invokeMethod(self, [self, generation, scanned, total] {
                    if (!self || !generation->load() || !self->m_duplicateScanning)
                        return;
                    self->m_duplicatesStatus->setText(
                        QStringLiteral("Comparing %1 / %2 files...").arg(scanned).arg(total));
                }, Qt::QueuedConnection);
            },
            lookup, store);
        if (!self || !generation->load())
            return;
        QMetaObject::invokeMethod(self, [self, generation, groups, sigRows, sigKind] {
            if (!self || !generation->load())
                return;
            if (self->m_nativeCache.isOpen() && !sigRows->isEmpty())
                self->m_nativeCache.putMany(sigKind, *sigRows);
            self->m_duplicateScanning = false;
            self->m_duplicateGroups = groups;
            self->m_duplicateSelected.clear();
            for (const auto &group : groups) {
                for (int i = 1; i < group.size(); i++)
                    self->m_duplicateSelected.insert(group[i].path);
            }
            self->m_duplicatesRescanButton->setEnabled(true);
            self->populateDuplicatesList();
            self->m_duplicatesStatus->setText(duplicateGroupStatus(groups.size()));
        }, Qt::QueuedConnection);
    };
    m_workPool.start(new LambdaRunnable(work));
}

void MainWindow::populateDuplicatesList()
{
    const QSignalBlocker blocker(m_duplicatesList);
    m_duplicatesList->setUpdatesEnabled(false);
    m_duplicatesList->clear();
    for (const auto &group : m_duplicateGroups) {
        auto *header = new QListWidgetItem(
            QStringLiteral("%1 copies · %2").arg(group.size()).arg(sizeLabel(group.first().sizeBytes)));
        header->setFlags(Qt::ItemIsEnabled);
        m_duplicatesList->addItem(header);
        for (const PhotoItem &photo : group) {
            auto *item = new QListWidgetItem(QStringLiteral("%1 — %2")
                                                 .arg(photo.name, photo.album.isEmpty()
                                                                      ? QStringLiteral("Photos")
                                                                      : photo.album));
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
            item->setCheckState(m_duplicateSelected.contains(photo.path) ? Qt::Checked : Qt::Unchecked);
            item->setData(Qt::UserRole, photo.path);
            m_duplicatesList->addItem(item);
        }
    }
    m_duplicatesList->setUpdatesEnabled(true);
    updateDuplicateSelection();
}

void MainWindow::updateDuplicateSelection()
{
    m_duplicateSelected.clear();
    for (int i = 0; i < m_duplicatesList->count(); i++) {
        QListWidgetItem *item = m_duplicatesList->item(i);
        if ((item->flags() & Qt::ItemIsUserCheckable) && item->checkState() == Qt::Checked)
            m_duplicateSelected.insert(item->data(Qt::UserRole).toString());
    }
    m_duplicatesTrashButton->setEnabled(!m_duplicateSelected.isEmpty() && !m_duplicateScanning);
    m_duplicatesTrashButton->setText(
        m_duplicateSelected.isEmpty()
            ? QStringLiteral("Move Selected to Trash")
            : QStringLiteral("Move %1 Selected to Trash").arg(m_duplicateSelected.size()));
}

void MainWindow::trashSelectedDuplicates()
{
    if (m_duplicateSelected.isEmpty() || m_config.libraryPath.isEmpty())
        return;
    if (QMessageBox::question(this, QStringLiteral("Move to trash"),
                              QStringLiteral("Move %1 to the trash? You can restore %2 later.")
                                  .arg(photoCountLabel(m_duplicateSelected.size()),
                                       m_duplicateSelected.size() == 1 ? QStringLiteral("it") : QStringLiteral("them")))
        != QMessageBox::Yes) {
        return;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QSet<QString> trashedPaths;
    int trashed = 0;
    for (const auto &group : m_duplicateGroups) {
        for (const PhotoItem &photo : group) {
            if (!m_duplicateSelected.contains(photo.path) || trashedPaths.contains(photo.path))
                continue;
            const auto entry = LibraryOps::trashPhoto(m_config.libraryPath, photo.path, now);
            if (!entry)
                continue;
            if (m_db.isOpen())
                m_db.addTrashItem(*entry);
            trashedPaths.insert(photo.path);
            trashed++;
        }
    }
    QVector<QVector<PhotoItem>> remaining;
    for (const auto &group : m_duplicateGroups) {
        QVector<PhotoItem> kept;
        for (const PhotoItem &photo : group) {
            if (!m_duplicateSelected.contains(photo.path))
                kept.push_back(photo);
        }
        if (kept.size() > 1)
            remaining.push_back(kept);
    }
    m_duplicateGroups = remaining;
    m_duplicateSelected.clear();
    populateDuplicatesList();
    m_duplicatesStatus->setText(duplicateGroupStatus(remaining.size()));
    m_status->setText(QStringLiteral("Moved %1 to the trash").arg(photoCountLabel(trashed)));
    rescan();
}

void MainWindow::importPhotos()
{
    if (!m_config.isConfigured) {
        QMessageBox::information(this, QStringLiteral("Import Photos"),
                                 QStringLiteral("Choose a library folder first."));
        return;
    }
    QStringList patterns;
    for (const QString &ext : MediaTypes::imageExtensions())
        patterns << QStringLiteral("*.%1").arg(ext);
    for (const QString &ext : MediaTypes::videoExtensions())
        patterns << QStringLiteral("*.%1").arg(ext);
    patterns.sort();
    const QString filter = QStringLiteral("Photos and videos (%1);;All files (*)").arg(patterns.join(QLatin1Char(' ')));
    const QStringList files = QFileDialog::getOpenFileNames(
        this, QStringLiteral("Import Photos"),
        QStandardPaths::writableLocation(QStandardPaths::PicturesLocation), filter);
    if (files.isEmpty())
        return;

    QStringList labels;
    QStringList albumPaths;
    labels << QStringLiteral("Photos (root)");
    albumPaths << QString();
    for (const Album &album : Organize::buildAlbums(m_items)) {
        if (album.path.isEmpty())
            continue;
        labels << album.path;
        albumPaths << album.path;
    }
    labels << QStringLiteral("New Album...");
    albumPaths << QString();
    bool ok = false;
    const QString choice = QInputDialog::getItem(this, QStringLiteral("Import to Album"),
                                                 QStringLiteral("Album:"), labels, 0, false, &ok);
    if (!ok)
        return;
    QString subFolder = albumPaths.value(labels.indexOf(choice));
    if (choice == labels.last()) {
        subFolder = QInputDialog::getText(this, QStringLiteral("New Album"),
                                          QStringLiteral("Album name:"), QLineEdit::Normal,
                                          QString(), &ok).trimmed();
        if (!ok || subFolder.isEmpty())
            return;
    }

    const QString libraryRoot = m_config.libraryPath;
    QPointer<MainWindow> self(this);
    m_workPool.start(new LambdaRunnable([self, libraryRoot, subFolder, files] {
        int imported = 0;
        for (const QString &file : files) {
            if (!MediaTypes::isSupported(file))
                continue;
            if (PhotoTransfer::importFile(libraryRoot, file, subFolder))
                imported++;
        }
        QMetaObject::invokeMethod(self, [self, imported] {
            if (!self)
                return;
            self->rescan();
            if (imported == 0) {
                QMessageBox::information(self, QStringLiteral("Import Photos"),
                                         QStringLiteral("No supported files were imported."));
            } else {
                self->m_status->setText(imported == 1 ? QStringLiteral("Imported 1 file")
                                                       : QStringLiteral("Imported %1 files").arg(imported));
            }
        }, Qt::QueuedConnection);
    }));
}

void MainWindow::exportSelected()
{
    const QStringList paths = selectedPhotoPaths();
    if (paths.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Export Selected"),
                                 QStringLiteral("Select one or more photos first."));
        return;
    }
    QString startDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (startDir.isEmpty())
        startDir = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Export to folder"), startDir);
    if (dir.isEmpty())
        return;
    QPointer<MainWindow> self(this);
    m_workPool.start(new LambdaRunnable([self, dir, paths] {
        int exported = 0;
        for (const QString &path : paths) {
            if (PhotoTransfer::exportFile(path, dir))
                exported++;
        }
        QMetaObject::invokeMethod(self, [self, dir, exported] {
            if (!self)
                return;
            if (exported == 0) {
                QMessageBox::warning(self, QStringLiteral("Export Selected"),
                                     QStringLiteral("No files were exported."));
            } else {
                self->m_status->setText(exported == 1
                                            ? QStringLiteral("Exported 1 file to %1").arg(dir)
                                            : QStringLiteral("Exported %1 files to %2").arg(exported).arg(dir));
            }
        }, Qt::QueuedConnection);
    }));
}

void MainWindow::writeBackupReport()
{
    if (!m_config.hasLibrary()) {
        QMessageBox::information(this, QStringLiteral("Backup Report"),
                                 QStringLiteral("Choose a library folder first."));
        return;
    }
    QString dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (dir.isEmpty())
        dir = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    const QString target = QDir(dir).filePath(QStringLiteral("portagallery_report.csv"));
    const QVector<PhotoItem> photos = m_items;
    QPointer<MainWindow> self(this);
    m_workPool.start(new LambdaRunnable([self, photos, target] {
        const auto written = BackupReport::write(photos, target);
        const BackupReport::Summary summary = BackupReport::summary(photos);
        QMetaObject::invokeMethod(self, [self, written, summary] {
            if (!self)
                return;
            if (!written) {
                QMessageBox::warning(self, QStringLiteral("Backup Report"),
                                     QStringLiteral("Could not save the report."));
                return;
            }
            QStringList albumLines;
            for (int i = 0; i < qMin(12, summary.albums.size()); i++)
                albumLines << QStringLiteral("%1: %2").arg(summary.albums[i].first).arg(summary.albums[i].second);
            const QString message = QStringLiteral("Total items: %1\nPhotos: %2   Videos: %3\nTotal size: %4\nAlbums:\n%5\nCSV saved to:\n%6")
                                        .arg(summary.total)
                                        .arg(summary.photos)
                                        .arg(summary.videos)
                                        .arg(sizeLabel(summary.totalBytes), albumLines.join(QLatin1Char('\n')), *written);
            QMessageBox::information(self, QStringLiteral("Backup Report"), message);
            self->m_status->setText(QStringLiteral("Backup report saved"));
        }, Qt::QueuedConnection);
    }));
}

void MainWindow::applyAlbumListLayout()
{
    if (!m_albumList)
        return;
    const bool grid = m_config.albumLayout == QLatin1String("grid");
    m_albumList->setViewMode(grid ? QListView::IconMode : QListView::ListMode);
    m_albumList->setFlow(grid ? QListView::LeftToRight : QListView::TopToBottom);
    m_albumList->setWrapping(grid);
    m_albumList->setResizeMode(grid ? QListView::Adjust : QListView::Fixed);
    m_albumList->setMovement(QListView::Static);
    m_albumList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_albumList->setWordWrap(grid);
    m_albumList->setIconSize(grid ? QSize(160, 120) : QSize());
    m_albumList->setGridSize(grid ? QSize(196, 194) : QSize());
    m_albumList->setSpacing(grid ? 8 : 0);
}

void MainWindow::applyCollectionListLayout()
{
    if (!m_collectionList)
        return;
    const bool grid = m_config.collectionLayout == QLatin1String("grid");
    m_collectionList->setViewMode(grid ? QListView::IconMode : QListView::ListMode);
    m_collectionList->setFlow(grid ? QListView::LeftToRight : QListView::TopToBottom);
    m_collectionList->setWrapping(grid);
    m_collectionList->setResizeMode(grid ? QListView::Adjust : QListView::Fixed);
    m_collectionList->setMovement(QListView::Static);
    m_collectionList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_collectionList->setWordWrap(grid);
    m_collectionList->setIconSize(grid ? QSize(160, 120) : QSize());
    m_collectionList->setGridSize(grid ? QSize(196, 194) : QSize());
    m_collectionList->setSpacing(grid ? 8 : 0);
}

void MainWindow::updateLayoutActions()
{
    const bool albumGrid = m_config.albumLayout == QLatin1String("grid");
    const bool collectionGrid = m_config.collectionLayout == QLatin1String("grid");
    if (m_albumLayoutButton) {
        m_albumLayoutButton->setText(QStringLiteral("Layout: %1")
                                         .arg(albumGrid ? QStringLiteral("Grid")
                                                        : QStringLiteral("List")));
    }
    if (m_collectionLayoutButton) {
        m_collectionLayoutButton->setText(QStringLiteral("Layout: %1")
                                              .arg(collectionGrid ? QStringLiteral("Grid")
                                                                  : QStringLiteral("List")));
    }
    const auto check = [](QAction *action, bool checked) {
        if (!action)
            return;
        const QSignalBlocker blocker(action);
        action->setChecked(checked);
    };
    check(m_albumListAction, !albumGrid);
    check(m_albumGridAction, albumGrid);
    check(m_collectionListAction, !collectionGrid);
    check(m_collectionGridAction, collectionGrid);
}

void MainWindow::setAlbumLayout(const QString &layout)
{
    const QString clean = layout == QLatin1String("grid") ? QStringLiteral("grid")
                                                           : QStringLiteral("list");
    if (m_config.albumLayout == clean) {
        updateLayoutActions();
        return;
    }
    if (!m_config.saveAlbumLayout(clean)) {
        QMessageBox::warning(this, QStringLiteral("PortaGallery"), m_config.lastError);
        updateLayoutActions();
        return;
    }
    m_diagnostics.log(QStringLiteral("LAYOUT albums=%1").arg(clean));
    updateLayoutActions();
    refreshAlbumsList();
}

void MainWindow::setCollectionLayout(const QString &layout)
{
    const QString clean = layout == QLatin1String("grid") ? QStringLiteral("grid")
                                                           : QStringLiteral("list");
    if (m_config.collectionLayout == clean) {
        updateLayoutActions();
        return;
    }
    if (!m_config.saveCollectionLayout(clean)) {
        QMessageBox::warning(this, QStringLiteral("PortaGallery"), m_config.lastError);
        updateLayoutActions();
        return;
    }
    m_diagnostics.log(QStringLiteral("LAYOUT collections=%1").arg(clean));
    updateLayoutActions();
    refreshCollectionsList();
}

void MainWindow::refreshAlbumsList()
{
    applyAlbumListLayout();
    const bool grid = m_config.albumLayout == QLatin1String("grid");
    const quint64 token = ++m_albumIconToken;
    m_albumList->clear();
    const QVector<Album> albums = Organize::buildAlbums(m_items);
    for (const Album &album : albums) {
        const QString count = photoCountLabel(album.photoCount);
        auto *item = new QListWidgetItem(
            grid ? QStringLiteral("%1\n%2").arg(album.name, count)
                 : QStringLiteral("%1  (%2)").arg(album.name, count));
        item->setData(Qt::UserRole, album.path);
        item->setToolTip(QStringLiteral("%1 · %2").arg(album.name, count));
        if (grid)
            item->setIcon(placeholderCoverIcon(QStringLiteral("▤")));
        m_albumList->addItem(item);
    }
    if (!grid)
        return;
    QSet<QString> coverPaths;
    for (const Album &album : albums) {
        if (!album.coverPhotoPath.isEmpty())
            coverPaths.insert(album.coverPhotoPath);
    }
    if (coverPaths.isEmpty())
        return;
    QHash<QString, PhotoItem> covers;
    for (const PhotoItem &photo : m_items) {
        if (coverPaths.contains(photo.path))
            covers.insert(photo.path, photo);
    }
    auto cache = std::make_shared<ThumbnailCache>(AppPaths::thumbnailsDir());
    QPointer<MainWindow> self(this);
    for (const Album &album : albums) {
        const auto it = covers.constFind(album.coverPhotoPath);
        if (it == covers.cend())
            continue;
        const PhotoItem cover = it.value();
        const QString albumPath = album.path;
        const double trustedRatio = trustedRatioFor(cover);
        m_thumbPool.start(new LambdaRunnable([self, token, albumPath, cover, trustedRatio, cache] {
            const QString target = ThumbnailKey::targetPath(AppPaths::thumbnailsDir(), cover);
            const QString path = QFileInfo::exists(target) ? target : cache->get(cover, trustedRatio);
            QImage image;
            if (!path.isEmpty())
                image = QImage(path);
            if (image.isNull())
                return;
            QMetaObject::invokeMethod(self, [self, token, albumPath, image] {
                if (!self || token != self->m_albumIconToken)
                    return;
                for (int i = 0; i < self->m_albumList->count(); i++) {
                    QListWidgetItem *item = self->m_albumList->item(i);
                    if (item && item->data(Qt::UserRole).toString() == albumPath) {
                        item->setIcon(coverIconFromImage(image));
                        break;
                    }
                }
            }, Qt::QueuedConnection);
        }));
    }
}

void MainWindow::refreshCollectionsList()
{
    applyCollectionListLayout();
    const bool grid = m_config.collectionLayout == QLatin1String("grid");
    m_collectionList->clear();
    if (!m_db.isOpen())
        return;
    const QMap<qint64, int> counts = m_db.virtualAlbumCounts();
    for (const VirtualAlbum &album : m_db.virtualAlbums()) {
        const QString count = photoCountLabel(counts.value(album.id));
        auto *item = new QListWidgetItem(
            grid ? QStringLiteral("%1\n%2").arg(album.name, count)
                 : QStringLiteral("%1  (%2)").arg(album.name, count));
        item->setData(Qt::UserRole, album.id);
        item->setData(Qt::UserRole + 1, album.name);
        item->setToolTip(QStringLiteral("%1 · %2").arg(album.name, count));
        if (grid)
            item->setIcon(placeholderCoverIcon(QStringLiteral("▣")));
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

void MainWindow::scheduleThumbnails(const QVector<PhotoItem> &photos)
{
    const auto generation = m_generation;
    if (!generation || !generation->load() || photos.isEmpty() || !m_grid)
        return;
    auto cache = std::make_shared<ThumbnailCache>(AppPaths::thumbnailsDir());
    QPointer<MainWindow> self(this);
    for (const PhotoItem &item : photos) {
        const QString key = ThumbnailKey::key(item.path, item.sizeBytes, item.modifiedAtMs);
        if (m_pendingThumbKeys.contains(key) || m_failedThumbKeys.contains(key))
            continue;
        if (!m_grid->needsThumbnail(item))
            continue;
        m_pendingThumbKeys.insert(key);
        const double trustedRatio = trustedRatioFor(item);
        auto work = [self, generation, item, key, trustedRatio, cache] {
            QString path;
            if (generation->load())
                path = cache->get(item, trustedRatio);
            QImage image;
            if (!path.isEmpty() && generation->load())
                image = QImage(path);
            if (!generation->load())
                return;
            QMetaObject::invokeMethod(self, [self, generation, item, key, image] {
                if (!self || !generation->load())
                    return;
                self->m_pendingThumbKeys.remove(key);
                if (image.isNull()) {
                    self->m_failedThumbKeys.insert(key);
                    self->m_grid->markThumbnailFailed(item);
                    return;
                }
                self->m_grid->setThumbnail(item, QPixmap::fromImage(image));
            }, Qt::QueuedConnection);
        };
        m_thumbPool.start(new LambdaRunnable(work));
    }
}

void MainWindow::scheduleMapThumbnails(const QVector<PhotoItem> &photos)
{
    if (photos.isEmpty() || !m_mapView)
        return;
    auto cache = std::make_shared<ThumbnailCache>(AppPaths::thumbnailsDir());
    QPointer<MainWindow> self(this);
    for (const PhotoItem &item : photos) {
        const QString key = ThumbnailKey::key(item.path, item.sizeBytes, item.modifiedAtMs);
        if (m_mapPendingThumbKeys.contains(key) || m_mapFailedThumbKeys.contains(key))
            continue;
        if (!m_mapView->needsThumbnail(item))
            continue;
        m_mapPendingThumbKeys.insert(key);
        const double trustedRatio = trustedRatioFor(item);
        m_thumbPool.start(new LambdaRunnable([self, item, key, trustedRatio, cache] {
            const QString path = cache->get(item, trustedRatio);
            QImage image;
            if (!path.isEmpty())
                image = QImage(path);
            QMetaObject::invokeMethod(self, [self, item, key, image] {
                if (!self)
                    return;
                self->m_mapPendingThumbKeys.remove(key);
                if (image.isNull()) {
                    self->m_mapFailedThumbKeys.insert(key);
                    self->m_mapView->markThumbnailFailed(item);
                    return;
                }
                self->m_mapView->setThumbnail(item, QPixmap::fromImage(image));
            }, Qt::QueuedConnection);
        }));
    }
}

void MainWindow::onMapVisiblePhotosChanged(const QVector<PhotoItem> &photos)
{
    scheduleMapThumbnails(photos);
}

void MainWindow::applyZoom(int level)
{
    if (m_gridMode != GridMode::Favorites &&
        DateGrouper::groupLevel(level) != m_gridGroupLevel) {
        refreshGrid();
        return;
    }
    m_grid->setZoomLevel(level);
}

void MainWindow::selectSortMode(const SortMode &mode)
{
    if (mode == m_sortMode)
        return;
    m_sortMode = mode;
    updateSortButton();
    refreshGrid();
}

void MainWindow::updateSortButton()
{
    if (m_sortButton)
        m_sortButton->setText(QStringLiteral("Sort: %1").arg(m_sortMode.label()));
}

void MainWindow::onGridPhotoActivated(int index)
{
    if (index < 0 || index >= m_displayed.size())
        return;
    ViewerDialog viewer(m_displayed, index, m_config.libraryPath, &m_db, this, &m_diagnostics);
    viewer.exec();
    if (viewer.changed())
        rescan();
}

void MainWindow::onDriveTick()
{
    if (!m_config.hasLibrary()) {
        m_driveMisses = 0;
        return;
    }
    const bool present = QFileInfo(m_config.libraryPath).isDir();
    if (present) {
        m_driveMisses = 0;
        if (m_driveMissing) {
            m_diagnostics.log(QStringLiteral("DRIVE present path=%1").arg(m_config.libraryPath));
            setDriveMissing(false);
            rescan();
        }
    } else {
        m_driveMisses++;
        if (m_driveMisses >= 3 && !m_driveMissing) {
            m_diagnostics.log(QStringLiteral("DRIVE missing path=%1").arg(m_config.libraryPath));
            setDriveMissing(true);
            refreshSettings();
        }
    }
}

void MainWindow::retryDrive()
{
    if (!m_config.hasLibrary())
        return;
    if (QFileInfo(m_config.libraryPath).isDir()) {
        if (m_driveMissing)
            m_diagnostics.log(QStringLiteral("DRIVE present path=%1").arg(m_config.libraryPath));
        m_driveMisses = 0;
        setDriveMissing(false);
        rescan();
    } else {
        updateStatus();
    }
}

void MainWindow::setDriveMissing(bool missing)
{
    m_driveMissing = missing;
    m_driveBanner->setVisible(missing);
    updateStatus();
}

void MainWindow::refreshSettings()
{
    if (!m_settingsPath)
        return;
    m_settingsPath->setText(m_config.libraryPath.isEmpty() ? QStringLiteral("Not set") : m_config.libraryPath);
    int videos = 0;
    for (const PhotoItem &item : m_items) {
        if (item.isVideo)
            videos++;
    }
    const int photos = m_items.size() - videos;
    const int albums = Organize::buildAlbums(m_items).size();
    const int trash = m_db.isOpen() ? m_db.trashItems().size() : 0;
    m_settingsStats->setText(QStringLiteral("Photos: %1\nVideos: %2\nAlbums: %3\nFavorites: %4\nTrash: %5")
                                 .arg(photos)
                                 .arg(videos)
                                 .arg(albums)
                                 .arg(m_favorites.size())
                                 .arg(trash));
    {
        const QSignalBlocker blocker(m_settingsHidden);
        m_settingsHidden->setChecked(m_config.showHiddenFolders);
    }
    if (m_settingsTheme) {
        const QSignalBlocker blocker(m_settingsTheme);
        const Theme::Mode mode = Theme::modeFromKey(m_config.theme);
        m_settingsTheme->setCurrentIndex(mode == Theme::Mode::Light ? 1
                                         : mode == Theme::Mode::Dark ? 2
                                                                     : 0);
    }
    if (m_settingsAccent) {
        const QSignalBlocker blocker(m_settingsAccent);
        const Theme::Accent accent = Theme::accentFromKey(m_config.accentColor);
        m_settingsAccent->setCurrentIndex(accent == Theme::Accent::Violet ? 1
                                          : accent == Theme::Accent::Green ? 2
                                          : accent == Theme::Accent::Amber ? 3
                                                                            : 0);
    }
    if (m_hiddenAction && m_hiddenAction->isChecked() != m_config.showHiddenFolders) {
        const QSignalBlocker blocker(m_hiddenAction);
        m_hiddenAction->setChecked(m_config.showHiddenFolders);
    }
    const QString logPath = m_diagnostics.logPath();
    m_settingsLogPath->setText(logPath.isEmpty()
                                   ? QStringLiteral("No log written yet for this session.")
                                   : QStringLiteral("Diagnostic log: %1").arg(logPath));
    m_settingsCopyLogButton->setEnabled(!logPath.isEmpty() && QFileInfo::exists(logPath));
}

void MainWindow::rebuildThumbnails()
{
    if (QMessageBox::question(this, QStringLiteral("Rebuild Thumbnails"),
                              QStringLiteral("All cached previews are deleted and regenerated with the current version."))
        != QMessageBox::Yes) {
        return;
    }
    const QDir dir(AppPaths::thumbnailsDir());
    int removed = 0;
    const QFileInfoList files = dir.entryInfoList(QDir::Files);
    for (const QFileInfo &file : files) {
        if (QFile::remove(file.absoluteFilePath()))
            removed++;
    }
    m_diagnostics.log(QStringLiteral("THUMBNAILS cleared=%1").arg(removed));
    m_grid->clearThumbnailState();
    m_pendingThumbKeys.clear();
    m_failedThumbKeys.clear();
    refreshGrid();
    refreshSettings();
    m_status->setText(removed == 1 ? QStringLiteral("Cleared 1 cached preview")
                                   : QStringLiteral("Cleared %1 cached previews").arg(removed));
}

void MainWindow::copyLogToDownloads()
{
    const QString source = m_diagnostics.logPath();
    if (source.isEmpty() || !QFileInfo::exists(source)) {
        QMessageBox::information(this, QStringLiteral("Diagnostic Log"),
                                 QStringLiteral("No log file yet."));
        return;
    }
    QString dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (dir.isEmpty())
        dir = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    const auto copied = PhotoTransfer::exportFile(source, dir);
    if (!copied) {
        QMessageBox::warning(this, QStringLiteral("Diagnostic Log"),
                             QStringLiteral("Could not copy the log file."));
        return;
    }
    m_status->setText(QStringLiteral("Copied log to %1").arg(*copied));
}

void MainWindow::scanMap()
{
    if (m_mapGeneration)
        m_mapGeneration->store(false);
    m_mapGeneration = std::make_shared<std::atomic_bool>(true);
    auto generation = m_mapGeneration;
    m_mapPendingThumbKeys.clear();
    m_mapFailedThumbKeys.clear();
    m_mapView->setPoints({});
    m_mapView->setVisible(false);
    m_mapEmpty->setVisible(false);
    m_mapRescanButton->setEnabled(false);

    QVector<PhotoItem> candidates;
    for (const PhotoItem &item : m_items) {
        if (!item.isVideo && Gps::isCandidate(item.path))
            candidates.push_back(item);
    }
    const QString gpsKind = QStringLiteral("gps");
    const QHash<QString, NativeCacheEntry> cached =
        m_nativeCache.isOpen() ? m_nativeCache.load(gpsKind) : QHash<QString, NativeCacheEntry>();

    // Paint the cached points at once. Only files with no valid cache row need a read.
    QVector<MapPhoto> cachedPoints;
    cachedPoints.reserve(candidates.size());
    QVector<PhotoItem> missing;
    for (const PhotoItem &item : candidates) {
        const auto it = cached.constFind(item.path);
        if (it != cached.cend() && it->sizeBytes == item.sizeBytes &&
            it->modifiedAt == item.modifiedAtMs) {
            const auto geo = Gps::decode(it->value);
            if (geo)
                cachedPoints.push_back(MapPhoto(item, geo->lat, geo->lon));
        } else {
            missing.push_back(item);
        }
    }
    // Read folders in path order so disk seeks stay low on hard drives.
    std::sort(missing.begin(), missing.end(), [](const PhotoItem &a, const PhotoItem &b) {
        return a.path < b.path;
    });

    const auto locationLabel = [](int count) {
        return count == 1 ? QStringLiteral("1 photo with location data")
                          : QStringLiteral("%1 photos with location data").arg(count);
    };
    if (!cachedPoints.isEmpty()) {
        m_mapView->setPoints(cachedPoints);
        m_mapView->setVisible(true);
        m_mapStatus->setText(locationLabel(cachedPoints.size()));
    }
    if (missing.isEmpty()) {
        m_mapRescanButton->setEnabled(true);
        m_mapEmpty->setVisible(cachedPoints.isEmpty());
        m_mapStatus->setText(cachedPoints.isEmpty() ? QString() : locationLabel(cachedPoints.size()));
        return;
    }

    const int totalMissing = int(missing.size());
    const int knownLocations = int(cachedPoints.size());
    const int knownScanned = int(candidates.size()) - totalMissing;
    m_mapStatus->setText(
        QStringLiteral("Scanning %1 photos for location...").arg(totalMissing));
    QPointer<MainWindow> self(this);
    m_workPool.start(new LambdaRunnable([self, generation, missing, gpsKind, totalMissing,
                                         knownLocations, knownScanned] {
        auto batchPoints = std::make_shared<QVector<MapPhoto>>();
        auto batchRows = std::make_shared<QVector<QPair<QString, NativeCacheEntry>>>();
        int found = knownLocations;
        int scanned = 0;
        QElapsedTimer elapsed;
        elapsed.start();
        const auto flush = [&](bool done) {
            auto points = batchPoints;
            auto rows = batchRows;
            batchPoints = std::make_shared<QVector<MapPhoto>>();
            batchRows = std::make_shared<QVector<QPair<QString, NativeCacheEntry>>>();
            const int scannedNow = scanned;
            const int foundNow = found;
            QMetaObject::invokeMethod(self, [self, generation, points, rows, gpsKind, done,
                                             scannedNow, foundNow, totalMissing, knownScanned] {
                if (!self || !generation->load())
                    return;
                if (self->m_nativeCache.isOpen() && !rows->isEmpty())
                    self->m_nativeCache.putMany(gpsKind, *rows);
                if (!points->isEmpty()) {
                    self->m_mapView->setVisible(true);
                    self->m_mapView->appendPoints(*points);
                }
                self->m_mapEmpty->setVisible(false);
                if (done) {
                    self->m_mapRescanButton->setEnabled(true);
                    self->m_mapEmpty->setVisible(foundNow == 0);
                    self->m_mapStatus->setText(
                        foundNow == 0
                            ? QString()
                            : (foundNow == 1
                                   ? QStringLiteral("1 photo with location data")
                                   : QStringLiteral("%1 photos with location data").arg(foundNow)));
                } else {
                    self->m_mapStatus->setText(
                        QStringLiteral("Scanning photos for location... %1 / %2")
                            .arg(scannedNow + knownScanned)
                            .arg(totalMissing + knownScanned));
                }
            }, Qt::QueuedConnection);
        };
        for (int i = 0; i < totalMissing; ++i) {
            if (!generation->load())
                return;
            const PhotoItem &item = missing[i];
            const auto geo = Gps::read(item.path);
            NativeCacheEntry entry;
            entry.sizeBytes = item.sizeBytes;
            entry.modifiedAt = item.modifiedAtMs;
            entry.value = Gps::encode(geo);
            batchRows->push_back({item.path, entry});
            if (geo) {
                batchPoints->push_back(MapPhoto(item, geo->lat, geo->lon));
                found++;
            }
            scanned++;
            const bool done = i + 1 == totalMissing;
            if (done || batchRows->size() >= 64 || elapsed.elapsed() >= 100) {
                flush(done);
                elapsed.restart();
            }
        }
    }));
}

void MainWindow::onMapPhotoActivated(const QString &path)
{
    for (int i = 0; i < m_items.size(); i++) {
        if (m_items[i].path != path)
            continue;
        ViewerDialog viewer(m_items, i, m_config.libraryPath, &m_db, this, &m_diagnostics);
        viewer.exec();
        if (viewer.changed())
            rescan();
        return;
    }
}

void MainWindow::updateStatus()
{
    if (!m_config.hasLibrary()) {
        m_status->setText(QStringLiteral("No library set. Use Library > Choose Folder..."));
        return;
    }
    if (m_driveMissing) {
        m_status->setText(QStringLiteral("Library folder not found: %1").arg(m_config.libraryPath));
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
