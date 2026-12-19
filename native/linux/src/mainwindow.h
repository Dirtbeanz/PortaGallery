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
class QSlider;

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

private:
    void scheduleThumbnails();
    void applyZoom(int level);
    void updateStatus();

    ConfigStore m_config;
    Database m_db;
    LibraryModel *m_model = nullptr;
    QListWidget *m_grid = nullptr;
    QLabel *m_status = nullptr;
    QSlider *m_zoom = nullptr;
    QThreadPool m_thumbPool;
    std::shared_ptr<std::atomic_bool> m_generation;
    QVector<PhotoItem> m_items;
    QString m_dbError;
};
