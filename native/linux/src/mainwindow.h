#pragma once

#include "configstore.h"
#include "database.h"
#include "scanner.h"

#include <QMainWindow>
#include <QThreadPool>
#include <atomic>
#include <memory>

class LibraryModel;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QSlider;
class QStackedWidget;
class QTabBar;

enum class GridMode { All, Album, Collection };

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

private:
    void showGrid(const QVector<PhotoItem> &photos);
    void refreshAlbumsList();
    void refreshCollectionsList();
    void refreshTrashList();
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
    QListWidget *m_albumList = nullptr;
    QListWidget *m_collectionList = nullptr;
    QListWidget *m_trashList = nullptr;
    QVector<TrashEntry> m_trashItems;
    GridMode m_gridMode = GridMode::All;
    QString m_albumPath;
    qint64 m_collectionId = -1;
    QString m_collectionName;
    QThreadPool m_thumbPool;
    std::shared_ptr<std::atomic_bool> m_generation;
    QVector<PhotoItem> m_items;     ///< All library photos.
    QVector<PhotoItem> m_displayed; ///< Photos in the grid (all, album, or collection).
    QString m_dbError;
};
