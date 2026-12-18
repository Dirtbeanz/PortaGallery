#include "gallerycontroller.h"

#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QTime>
#include <QtConcurrent>
#include <utility>

#include "database.h"

GalleryController::GalleryController(const QString &dataDir, QObject *parent)
    : QObject(parent), m_dataDir(dataDir) {
    m_dbPath = QDir(m_dataDir).filePath(QStringLiteral("photo_gallery.db"));
    m_config = loadConfig(m_dataDir);
    reloadMetadata();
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

void GalleryController::reloadMetadata() {
    const Database db(m_dbPath);
    m_favorites = db.loadFavorites();
    m_notes = db.loadNotes();
    m_dateOverrides = db.loadDateOverrides();
    m_rotationOverrides = db.loadRotationOverrides();
}

QList<Photo> GalleryController::applyMetadata(const QList<Photo> &photos) const {
    QList<Photo> result;
    result.reserve(photos.size());
    for (const Photo &source : photos) {
        Photo photo = source;
        photo.isFavorite = m_favorites.contains(photo.path);
        const auto note = m_notes.constFind(photo.path);
        if (note != m_notes.constEnd()) {
            photo.tags = note.value().tags;
            photo.comment = note.value().comment;
        } else {
            photo.tags.clear();
            photo.comment.clear();
        }
        const int turns = m_rotationOverrides.value(photo.path, 0);
        photo.rotation = ((turns % 4) + 4) % 4;
        photo.hasDateOverride = m_dateOverrides.contains(photo.path);
        photo.dateTaken = photo.hasDateOverride ? m_dateOverrides.value(photo.path)
                                                : photo.exifDateTaken;
        result.append(std::move(photo));
    }
    return result;
}

void GalleryController::setPhotos(const QList<Photo> &photos) {
    m_photos = applyMetadata(photos);
    m_photoVariant.clear();
    m_photoVariant.reserve(m_photos.size());
    for (const Photo &photo : m_photos) {
        m_photoVariant.append(photo.toVariantMap());
    }
    emit photosChanged();
}

void GalleryController::refreshPhotos() {
    const QList<Photo> current = m_photos;
    setPhotos(current);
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

void GalleryController::setFavorite(const QString &path, bool favorite) {
    if (path.isEmpty()) return;
    const Database db(m_dbPath);
    QString error;
    if (!db.setFavorite(path, favorite, &error)) {
        setError(QStringLiteral("Could not save favorite: %1").arg(error));
        return;
    }
    if (favorite) {
        m_favorites.insert(path);
    } else {
        m_favorites.remove(path);
    }
    refreshPhotos();
    setError(QString());
}

void GalleryController::rotate(const QString &path, int delta) {
    if (path.isEmpty()) return;
    const int current = m_rotationOverrides.value(path, 0);
    const int turns = ((current + delta) % 4 + 4) % 4;
    const Database db(m_dbPath);
    QString error;
    if (!db.setRotationOverride(path, turns, &error)) {
        setError(QStringLiteral("Could not save rotation: %1").arg(error));
        return;
    }
    if (turns == 0) {
        m_rotationOverrides.remove(path);
    } else {
        m_rotationOverrides.insert(path, turns);
    }
    refreshPhotos();
    setError(QString());
}

void GalleryController::saveNotes(const QString &path, const QString &tagsText,
                                  const QString &comment) {
    if (path.isEmpty()) return;
    QStringList tags;
    const QStringList parts = tagsText.split(QLatin1Char(','));
    for (const QString &part : parts) {
        const QString tag = part.trimmed();
        if (!tag.isEmpty() && !tags.contains(tag)) tags.append(tag);
    }
    const QString cleanComment = comment.trimmed();
    const Database db(m_dbPath);
    QString error;
    if (!db.saveNotes(path, tags, cleanComment, &error)) {
        setError(QStringLiteral("Could not save tags and comment: %1").arg(error));
        return;
    }
    if (tags.isEmpty() && cleanComment.isEmpty()) {
        m_notes.remove(path);
    } else {
        m_notes.insert(path, PhotoNotes{tags, cleanComment});
    }
    refreshPhotos();
    setError(QString());
}

void GalleryController::setDateOverride(const QString &path,
                                        const QString &dateText) {
    if (path.isEmpty()) return;
    const Database db(m_dbPath);
    QString error;
    const QString trimmed = dateText.trimmed();
    if (trimmed.isEmpty()) {
        if (!db.setDateOverride(path, 0, false, &error)) {
            setError(QStringLiteral("Could not clear date: %1").arg(error));
            return;
        }
        m_dateOverrides.remove(path);
    } else {
        const QDate date = QDate::fromString(trimmed, QStringLiteral("yyyy-MM-dd"));
        if (!date.isValid()) {
            setError(QStringLiteral("Use a date in YYYY-MM-DD format"));
            return;
        }
        const QDateTime localDateTime(date, QTime(0, 0), Qt::LocalTime);
        const qint64 millis = localDateTime.toMSecsSinceEpoch();
        if (!db.setDateOverride(path, millis, true, &error)) {
            setError(QStringLiteral("Could not save date: %1").arg(error));
            return;
        }
        m_dateOverrides.insert(path, millis);
    }
    refreshPhotos();
    setError(QString());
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
