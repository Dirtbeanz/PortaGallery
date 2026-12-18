#pragma once

#include <QFutureWatcher>
#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariantList>

#include "appconfig.h"
#include "photo.h"
#include "scanner.h"

class GalleryController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList photos READ photos NOTIFY photosChanged)
    Q_PROPERTY(QString libraryPath READ libraryPath NOTIFY libraryPathChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY errorTextChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(int photoCount READ photoCount NOTIFY photosChanged)

public:
    explicit GalleryController(const QString &dataDir, QObject *parent = nullptr);

    QVariantList photos() const { return m_photoVariant; }
    QString libraryPath() const { return m_config.libraryPath; }
    QString statusText() const { return m_statusText; }
    QString errorText() const { return m_errorText; }
    bool busy() const { return m_busy; }
    int photoCount() const { return m_photos.size(); }

    Q_INVOKABLE void chooseLibrary(const QUrl &folderUrl);
    Q_INVOKABLE void rescan();

signals:
    void photosChanged();
    void libraryPathChanged();
    void statusTextChanged();
    void errorTextChanged();
    void busyChanged();

private slots:
    void onScanFinished();

private:
    void setPhotos(const QList<Photo> &photos);
    void startScan();
    void setError(const QString &text);
    void setStatus(const QString &text);

    QString m_dataDir;
    QString m_dbPath;
    AppConfig m_config;
    QList<Photo> m_photos;
    QVariantList m_photoVariant;
    bool m_busy = false;
    QString m_statusText;
    QString m_errorText;
    QFutureWatcher<ScanResult> m_watcher;
};
