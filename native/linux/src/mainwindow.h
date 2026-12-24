#pragma once

#include "configstore.h"
#include "database.h"
#include "diagnostics.h"
#include "gridlayout.h"
#include "mapview.h"
#include "nativecache.h"
#include "scanner.h"

#include <QMainWindow>
#include <QSet>
#include <QThreadPool>
#include <atomic>
#include <memory>

class LibraryModel;
class PhotoGridWidget;
class QAction;
class QCheckBox;
class QComboBox;
class QEvent;
class QLabel;
class QLineEdit;
class QListWidget;
class QKeyEvent;
class QListWidgetItem;
class QPushButton;
class QSlider;
class QStackedWidget;
class QTabBar;
class QTimer;

enum class GridMode { All, Album, Collection, Favorites };

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void keyPressEvent(QKeyEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void chooseLibrary();
    void setShowHidden(bool value);
    void setThemeMode(int index);
    void setAccentColor(int index);
    void rescan();
    void onPhotosChanged(const QVector<PhotoItem> &photos);
    void onGridPhotoActivated(int index);
    void onTabChanged(int index);
    void onContextAction();
    void onBack();
    void onAlbumActivated(QListWidgetItem *item);
    void onCollectionActivated(QListWidgetItem *item);
    void newCollection();
    void renameCollection();
    void deleteCollection();
    void restoreSelectedTrash();
    void emptyTrash();
    void onSearchChanged(const QString &text);
    void onSelectionChanged();
    void favoriteSelected();
    void moveSelectedToAlbum();
    void trashSelected();
    void renameAlbum();
    void dissolveAlbum();
    void deleteAlbum();
    void scanDuplicates();
    void updateDuplicateSelection();
    void trashSelectedDuplicates();
    void importPhotos();
    void exportSelected();
    void writeBackupReport();
    void onDriveTick();
    void retryDrive();
    void refreshSettings();
    void rebuildThumbnails();
    void copyLogToDownloads();
    void scanMap();
    void onMapPhotoActivated(const QString &path);
    void onVisiblePhotosChanged(const QVector<PhotoItem> &photos);
    void onMapVisiblePhotosChanged(const QVector<PhotoItem> &photos);

private:
    void showGrid(const QVector<DateSection> &sections);
    void refreshGrid();
    void reloadMetadata();
    void returnToAlbums();
    bool allSelectedFavorite() const;
    void refreshAlbumsList();
    void refreshCollectionsList();
    void refreshTrashList();
    void populateDuplicatesList();
    void setDriveMissing(bool missing);
    void selectSortMode(const SortMode &mode);
    void updateSortButton();
    void openAlbum(const QString &path);
    void openCollection(qint64 id, const QString &name);
    void addSelectedToCollection();
    void removeSelectedFromCollection();
    QStringList selectedPhotoPaths() const;
    void scheduleThumbnails(const QVector<PhotoItem> &photos);
    void scheduleMapThumbnails(const QVector<PhotoItem> &photos);
    void setAlbumLayout(const QString &layout);
    void setCollectionLayout(const QString &layout);
    void applyAlbumListLayout();
    void applyCollectionListLayout();
    void updateLayoutActions();
    void focusSearch();
    void closeSearch();
    bool handleShortcut(QKeyEvent *event);
    void applyZoom(int level);
    void updateStatus();
    void updateGridHeader();
    void updateSelectionActions();
    void applyThemeToWidgets();

    DiagnosticLog m_diagnostics;
    ConfigStore m_config;
    Database m_db;
    NativeCache m_nativeCache;
    LibraryModel *m_model = nullptr;
    QTabBar *m_tabs = nullptr;
    QStackedWidget *m_pages = nullptr;
    PhotoGridWidget *m_grid = nullptr;
    QLabel *m_status = nullptr;
    QSlider *m_zoom = nullptr;
    QPushButton *m_backButton = nullptr;
    QLabel *m_viewTitle = nullptr;
    QPushButton *m_contextAction = nullptr;
    QLineEdit *m_searchEdit = nullptr;
    QPushButton *m_favoriteSelectedButton = nullptr;
    QPushButton *m_moveSelectedButton = nullptr;
    QPushButton *m_trashSelectedButton = nullptr;
    QPushButton *m_exportSelectedButton = nullptr;
    QPushButton *m_selectAllButton = nullptr;
    QPushButton *m_clearSelectionButton = nullptr;
    QLabel *m_selectionLabel = nullptr;
    QPushButton *m_albumLayoutButton = nullptr;
    QPushButton *m_collectionLayoutButton = nullptr;
    QAction *m_albumListAction = nullptr;
    QAction *m_albumGridAction = nullptr;
    QAction *m_collectionListAction = nullptr;
    QAction *m_collectionGridAction = nullptr;
    QPushButton *m_albumRenameButton = nullptr;
    QPushButton *m_albumDissolveButton = nullptr;
    QPushButton *m_albumDeleteButton = nullptr;
    QPushButton *m_driveBanner = nullptr;
    QPushButton *m_sortButton = nullptr;
    QPushButton *m_duplicatesTrashButton = nullptr;
    QPushButton *m_duplicatesRescanButton = nullptr;
    QLabel *m_duplicatesStatus = nullptr;
    QListWidget *m_duplicatesList = nullptr;
    QListWidget *m_albumList = nullptr;
    QListWidget *m_collectionList = nullptr;
    QListWidget *m_trashList = nullptr;
    QLabel *m_settingsPath = nullptr;
    QLabel *m_settingsStats = nullptr;
    QCheckBox *m_settingsHidden = nullptr;
    QComboBox *m_settingsTheme = nullptr;
    QComboBox *m_settingsAccent = nullptr;
    QLabel *m_settingsLogPath = nullptr;
    QPushButton *m_settingsCopyLogButton = nullptr;
    MapView *m_mapView = nullptr;
    QLabel *m_mapStatus = nullptr;
    QLabel *m_mapEmpty = nullptr;
    QPushButton *m_mapRescanButton = nullptr;
    QAction *m_hiddenAction = nullptr;
    QTimer *m_driveTimer = nullptr;
    QVector<TrashEntry> m_trashItems;
    GridMode m_gridMode = GridMode::All;
    QString m_albumPath;
    qint64 m_collectionId = -1;
    QString m_collectionName;
    QThreadPool m_thumbPool;
    QThreadPool m_workPool;
    QSet<QString> m_pendingThumbKeys;
    QSet<QString> m_failedThumbKeys;
    QSet<QString> m_mapPendingThumbKeys;
    QSet<QString> m_mapFailedThumbKeys;
    quint64 m_albumIconToken = 0;
    std::shared_ptr<std::atomic_bool> m_generation;
    std::shared_ptr<std::atomic_bool> m_duplicateGeneration;
    std::shared_ptr<std::atomic_bool> m_mapGeneration;
    QVector<QVector<PhotoItem>> m_duplicateGroups;
    QSet<QString> m_duplicateSelected;
    SortMode m_sortMode;
    QMap<QString, int> m_rotations;
    std::optional<ZoomAnchor> m_pendingGridAnchor;
    int m_gridGroupLevel = -1;
    bool m_duplicateScanning = false;
    bool m_driveMissing = false;
    int m_driveMisses = 0;
    int m_cacheCount = 0;
    QVector<PhotoItem> m_items;     ///< All library photos.
    QVector<PhotoItem> m_displayed; ///< Photos in the grid (all, album, collection, or favorites).
    QSet<QString> m_favorites;
    QMap<QString, PhotoNotes> m_notes;
    QString m_dbError;
};
