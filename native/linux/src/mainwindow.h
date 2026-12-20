#pragma once

#include "configstore.h"
#include "database.h"
#include "scanner.h"

#include <QMainWindow>
#include <QSet>
#include <QThreadPool>
#include <atomic>
#include <memory>

class LibraryModel;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QSlider;
class QStackedWidget;
class QTabBar;

enum class GridMode { All, Album, Collection, Favorites };

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

private slots:
    void chooseLibrary();
    void setShowHidden(bool value);
    void rescan();
    void onPhotosChanged(const QVector<PhotoItem> &photos);
    void onItemDoubleClicked();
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

private:
    void showGrid(const QVector<PhotoItem> &photos);
    void refreshGrid();
    void reloadMetadata();
    void returnToAlbums();
    bool allSelectedFavorite() const;
    void refreshAlbumsList();
    void refreshCollectionsList();
    void refreshTrashList();
    void populateDuplicatesList();
    void openAlbum(const QString &path);
    void openCollection(qint64 id, const QString &name);
    void addSelectedToCollection();
    void removeSelectedFromCollection();
    QStringList selectedPhotoPaths() const;
    void scheduleThumbnails();
    void applyZoom(int level);
    void updateStatus();
    void updateGridHeader();

    ConfigStore m_config;
    Database m_db;
    LibraryModel *m_model = nullptr;
    QTabBar *m_tabs = nullptr;
    QStackedWidget *m_pages = nullptr;
    QListWidget *m_grid = nullptr;
    QLabel *m_status = nullptr;
    QSlider *m_zoom = nullptr;
    QPushButton *m_backButton = nullptr;
    QLabel *m_viewTitle = nullptr;
    QPushButton *m_contextAction = nullptr;
    QLineEdit *m_searchEdit = nullptr;
    QPushButton *m_favoriteSelectedButton = nullptr;
    QPushButton *m_moveSelectedButton = nullptr;
    QPushButton *m_trashSelectedButton = nullptr;
    QPushButton *m_albumRenameButton = nullptr;
    QPushButton *m_albumDissolveButton = nullptr;
    QPushButton *m_albumDeleteButton = nullptr;
    QListWidget *m_duplicatesList = nullptr;
    QLabel *m_duplicatesStatus = nullptr;
    QPushButton *m_duplicatesTrashButton = nullptr;
    QPushButton *m_duplicatesRescanButton = nullptr;
    QListWidget *m_albumList = nullptr;
    QListWidget *m_collectionList = nullptr;
    QListWidget *m_trashList = nullptr;
    QVector<TrashEntry> m_trashItems;
    GridMode m_gridMode = GridMode::All;
    QString m_albumPath;
    qint64 m_collectionId = -1;
    QString m_collectionName;
    QThreadPool m_thumbPool;
    QThreadPool m_workPool;
    std::shared_ptr<std::atomic_bool> m_generation;
    std::shared_ptr<std::atomic_bool> m_duplicateGeneration;
    QVector<QVector<PhotoItem>> m_duplicateGroups;
    QSet<QString> m_duplicateSelected;
    bool m_duplicateScanning = false;
    QVector<PhotoItem> m_items;     ///< All library photos.
    QVector<PhotoItem> m_displayed; ///< Photos in the grid (all, album, collection, or favorites).
    QSet<QString> m_favorites;
    QMap<QString, PhotoNotes> m_notes;
    QString m_dbError;
};
