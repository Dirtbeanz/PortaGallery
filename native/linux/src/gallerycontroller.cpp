#include "gallerycontroller.h"

#include <QDir>
#include <QFileInfo>
#include <QtConcurrent>

#include "database.h"

GalleryController::GalleryController(const QString &dataDir, QObject *parent)
    : QObject(parent), m_dataDir(dataDir) {
    m_dbPath = QDir(m_dataDir).filePath(QStringLiteral("photo_gallery.db"));
    m_config = loadConfig(m_dataDir);
    connect(&m_watcher, &QFutureWatcher<ScanResult>::finished, this,
            &GalleryController::onScanFinished);

    if (m_config.libraryPath.isEmpty()) {
        m_statusText = QStringLiteral("Choose a photo folder to start");
        return;
    }

    const Database db(m_dbPath);
    QString cacheError;
    const QList<Photo> cached = db.loadPhotos(m_config.libraryPath, &cacheError);
    setPhotos(cached);
    if (!cacheError.isEmpty()) m_errorText = cacheError;

    if (QFileInfo(m_config.libraryPath).isDir()) {
        startScan();
    } else {
        if (m_errorText.isEmpty()) {
            m_errorText = QStringLiteral("Library folder is not available: %1")
                              .arg(m_config.libraryPath);
        }
        m_statusText = QStringLiteral("%1 items").arg(m_photos.size());
    }
}

void GalleryController::setPhotos(const QList<Photo> &photos) {
    m_photos = photos;
    m_photoVariant.clear();
    m_photoVariant.reserve(m_photos.size());
    for (const Photo &photo : m_photos) {
        m_photoVariant.append(photo.toVariantMap());
    }
    emit photosChanged();
}

void GalleryController::setError(const QString &text) {
    if (m_errorText == text) return;
    m_errorText = text;
    emit errorTextChanged();
}

void GalleryController::setStatus(const QString &text) {
    if (m_statusText == text) return;
    m_statusText = text;
    emit statusTextChanged();
}

void GalleryController::chooseLibrary(const QUrl &folderUrl) {
    if (m_busy) return;
    QString path = folderUrl.isLocalFile() ? folderUrl.toLocalFile()
                                           : folderUrl.toString();
    path = QDir::cleanPath(path);
    if (path.isEmpty() || !QFileInfo(path).isDir()) {
        setError(QStringLiteral("Folder does not exist: %1").arg(path));
        return;
    }

    m_config.libraryPath = path;
    QString configError;
    if (!saveConfig(m_dataDir, m_config, &configError)) {
        setError(QStringLiteral("Could not save config: %1").arg(configError));
        return;
    }
    emit libraryPathChanged();
    setError(QString());

    const Database db(m_dbPath);
    QString cacheError;
    setPhotos(db.loadPhotos(path, &cacheError));
    if (!cacheError.isEmpty()) setError(cacheError);
    startScan();
}

void GalleryController::rescan() {
    if (m_busy) return;
    if (m_config.libraryPath.isEmpty()) {
        setError(QStringLiteral("Choose a photo folder first"));
        return;
    }
    if (!QFileInfo(m_config.libraryPath).isDir()) {
        setError(QStringLiteral("Library folder is not available: %1")
                     .arg(m_config.libraryPath));
        return;
    }
    setError(QString());
    startScan();
}

void GalleryController::startScan() {
    if (m_busy) return;
    m_busy = true;
    emit busyChanged();
    setStatus(QStringLiteral("Scanning library..."));

    const QString root = m_config.libraryPath;
    const bool showHidden = m_config.showHiddenFolders;
    const QString dbPath = m_dbPath;
    m_watcher.setFuture(QtConcurrent::run([root, showHidden, dbPath]() {
        ScanResult result = Scanner::scan(root, showHidden);
        if (!result.ok) return result;
        const Database db(dbPath);
        QString error;
        if (!db.replacePhotos(result.photos, &error)) {
            result.error = error.isEmpty()
                               ? QStringLiteral("Could not save library cache")
                               : QStringLiteral("Could not save library cache: ") +
                                     error;
        }
        return result;
    }));
}

void GalleryController::onScanFinished() {
    const ScanResult result = m_watcher.result();
    m_busy = false;
    emit busyChanged();

    if (!result.ok) {
        setError(result.error.isEmpty() ? QStringLiteral("Scan failed")
                                        : result.error);
        setStatus(QStringLiteral("%1 items").arg(m_photos.size()));
        return;
    }

    setPhotos(result.photos);
    setError(result.error);
    setStatus(QStringLiteral("%1 items").arg(m_photos.size()));
}
