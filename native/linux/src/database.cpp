#include "database.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QVariant>
#include <atomic>
#include <cmath>

namespace {

std::atomic<quint64> g_connectionCounter{0};

QString nextConnectionName() {
    return QStringLiteral("portagallery_%1")
        .arg(g_connectionCounter.fetch_add(1, std::memory_order_relaxed));
}

void closeConnection(const QString &connectionName) {
    {
        QSqlDatabase db = QSqlDatabase::database(connectionName, false);
        if (db.isValid()) db.close();
    }
    QSqlDatabase::removeDatabase(connectionName);
}

bool applySchema(QSqlDatabase &db, QString *errorOut) {
    QFile file(QStringLiteral(":/resources/schema.sql"));
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Embedded schema.sql is missing");
        }
        return false;
    }
    const QString sql = QString::fromUtf8(file.readAll());
    const QStringList statements = sql.split(QLatin1Char(';'));
    for (const QString &raw : statements) {
        const QString statement = raw.trimmed();
        if (statement.isEmpty()) continue;
        QSqlQuery query(db);
        if (!query.exec(statement)) {
            if (errorOut) {
                *errorOut = QStringLiteral("Schema error: %1")
                                .arg(query.lastError().text());
            }
            return false;
        }
    }
    return true;
}

QString cleanRoot(const QString &root) {
    QString path = QDir::cleanPath(root);
    while (path.size() > 1 && path.endsWith(QLatin1Char('/'))) {
        path.chop(1);
    }
    return path;
}

}  // namespace

Database::Database(const QString &dbPath) : m_dbPath(dbPath) {}

QList<Photo> Database::loadPhotos(const QString &root,
                                  QString *errorOut) const {
    QList<Photo> photos;
    const QString connectionName = nextConnectionName();
    {
        QSqlDatabase db =
            QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
        db.setDatabaseName(m_dbPath);
        if (!db.open()) {
            if (errorOut) {
                *errorOut = QStringLiteral("Could not open database: %1")
                                .arg(db.lastError().text());
            }
            db = QSqlDatabase();
            QSqlDatabase::removeDatabase(connectionName);
            return photos;
        }
        if (!applySchema(db, errorOut)) {
            db.close();
            db = QSqlDatabase();
            QSqlDatabase::removeDatabase(connectionName);
            return photos;
        }

        QSqlQuery query(db);
        query.setForwardOnly(true);
        if (!query.exec(QStringLiteral(
                "SELECT path, name, album, size_bytes, modified_at, is_video, "
                "aspect_ratio, date_taken FROM photo_cache "
                "ORDER BY modified_at DESC"))) {
            if (errorOut) {
                *errorOut = QStringLiteral("Could not read photo cache: %1")
                                .arg(query.lastError().text());
            }
        } else {
            const QString clean = cleanRoot(root);
            const QString prefix =
                clean == QStringLiteral("/") ? clean : clean + QLatin1Char('/');
            while (query.next()) {
                const QString path = query.value(0).toString();
                if (path != clean && !path.startsWith(prefix)) continue;
                Photo photo;
                photo.path = path;
                photo.name = query.value(1).toString();
                photo.album = query.value(2).toString();
                photo.sizeBytes = query.value(3).toLongLong();
                photo.modifiedAt = query.value(4).toLongLong();
                photo.isVideo = query.value(5).toInt() != 0;
                photo.aspectRatio = query.value(6).toDouble();
                if (!(photo.aspectRatio > 0.0) ||
                    !std::isfinite(photo.aspectRatio)) {
                    photo.aspectRatio = photo.isVideo ? (16.0 / 9.0) : 1.0;
                }
                const QVariant dateValue = query.value(7);
                photo.dateTaken = dateValue.isNull()
                                      ? -1
                                      : dateValue.toLongLong();
                photo.exifDateTaken = photo.dateTaken;
                photos.append(photo);
            }
        }
        db.close();
        db = QSqlDatabase();
    }
    QSqlDatabase::removeDatabase(connectionName);
    return photos;
}

bool Database::replacePhotos(const QList<Photo> &photos, QString *errorOut) const {
    const QString connectionName = nextConnectionName();
    bool ok = false;
    {
        QSqlDatabase db =
            QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
        db.setDatabaseName(m_dbPath);
        if (!db.open()) {
            if (errorOut) {
                *errorOut = QStringLiteral("Could not open database: %1")
                                .arg(db.lastError().text());
            }
            db = QSqlDatabase();
            QSqlDatabase::removeDatabase(connectionName);
            return false;
        }
        if (!applySchema(db, errorOut)) {
            db.close();
            db = QSqlDatabase();
            QSqlDatabase::removeDatabase(connectionName);
            return false;
        }

        if (!db.transaction()) {
            if (errorOut) {
                *errorOut = QStringLiteral("Could not start transaction: %1")
                                .arg(db.lastError().text());
            }
        } else {
            ok = true;
            {
                QSqlQuery del(db);
                if (!del.exec(QStringLiteral("DELETE FROM photo_cache"))) {
                    ok = false;
                    if (errorOut) {
                        *errorOut = QStringLiteral("Could not clear cache: %1")
                                        .arg(del.lastError().text());
                    }
                }
            }
            if (ok) {
                QSqlQuery insert(db);
                if (!insert.prepare(QStringLiteral(
                        "INSERT INTO photo_cache "
                        "(path, name, album, size_bytes, modified_at, is_video, "
                        "aspect_ratio, date_taken, ratio_version, date_version) "
                        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, 2, 2)"))) {
                    ok = false;
                    if (errorOut) {
                        *errorOut = QStringLiteral("Could not prepare cache: %1")
                                        .arg(insert.lastError().text());
                    }
                }
                for (const Photo &photo : photos) {
                    if (!ok) break;
                    insert.bindValue(0, photo.path);
                    insert.bindValue(1, photo.name);
                    insert.bindValue(2, photo.album);
                    insert.bindValue(3, QVariant::fromValue<qlonglong>(photo.sizeBytes));
                    insert.bindValue(4, QVariant::fromValue<qlonglong>(photo.modifiedAt));
                    insert.bindValue(5, photo.isVideo ? 1 : 0);
                    insert.bindValue(6, photo.aspectRatio);
                    insert.bindValue(7, photo.exifDateTaken >= 0
                                            ? QVariant::fromValue<qlonglong>(photo.exifDateTaken)
                                            : QVariant());
                    if (!insert.exec()) {
                        ok = false;
                        if (errorOut) {
                            *errorOut = QStringLiteral("Could not write cache: %1")
                                            .arg(insert.lastError().text());
                        }
                    }
                }
            }
            if (ok) {
                if (!db.commit()) {
                    ok = false;
                    if (errorOut) {
                        *errorOut = QStringLiteral("Could not commit cache: %1")
                                        .arg(db.lastError().text());
                    }
                }
            } else {
                db.rollback();
            }
        }
        db.close();
        db = QSqlDatabase();
    }
    QSqlDatabase::removeDatabase(connectionName);
    return ok;
}

bool Database::withDb(
    const std::function<bool(QSqlDatabase &, QString *)> &fn,
    QString *errorOut) const {
    const QString connectionName = nextConnectionName();
    bool ok = false;
    {
        QSqlDatabase db =
            QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
        db.setDatabaseName(m_dbPath);
        if (!db.open()) {
            if (errorOut) {
                *errorOut = QStringLiteral("Could not open database: %1")
                                .arg(db.lastError().text());
            }
        } else if (applySchema(db, errorOut)) {
            ok = fn(db, errorOut);
        }
        if (db.isOpen()) db.close();
        db = QSqlDatabase();
    }
    QSqlDatabase::removeDatabase(connectionName);
    return ok;
}

QSet<QString> Database::loadFavorites() const {
    QSet<QString> result;
    withDb(
        [&result](QSqlDatabase &db, QString *) {
            QSqlQuery query(db);
            query.setForwardOnly(true);
            if (!query.exec(QStringLiteral("SELECT path FROM favorites"))) {
                return false;
            }
            while (query.next()) {
                const QString path = query.value(0).toString();
                if (!path.isEmpty()) result.insert(path);
            }
            return true;
        },
        nullptr);
    return result;
}

QHash<QString, PhotoNotes> Database::loadNotes() const {
    QHash<QString, PhotoNotes> result;
    withDb(
        [&result](QSqlDatabase &db, QString *) {
            QSqlQuery query(db);
            query.setForwardOnly(true);
            if (!query.exec(QStringLiteral(
                    "SELECT path, tags, comment FROM notes"))) {
                return false;
            }
            while (query.next()) {
                const QString path = query.value(0).toString();
                if (path.isEmpty()) continue;
                PhotoNotes notes;
                const QString rawTags = query.value(1).toString();
                const QStringList parts = rawTags.split(QLatin1Char(','));
                for (const QString &part : parts) {
                    const QString tag = part.trimmed();
                    if (!tag.isEmpty()) notes.tags.append(tag);
                }
                notes.comment = query.value(2).toString().trimmed();
                result.insert(path, notes);
            }
            return true;
        },
        nullptr);
    return result;
}

QHash<QString, qint64> Database::loadDateOverrides() const {
    QHash<QString, qint64> result;
    withDb(
        [&result](QSqlDatabase &db, QString *) {
            QSqlQuery query(db);
            query.setForwardOnly(true);
            if (!query.exec(QStringLiteral(
                    "SELECT path, date_taken FROM date_overrides"))) {
                return false;
            }
            while (query.next()) {
                const QString path = query.value(0).toString();
                if (!path.isEmpty()) {
                    result.insert(path, query.value(1).toLongLong());
                }
            }
            return true;
        },
        nullptr);
    return result;
}

QHash<QString, int> Database::loadRotationOverrides() const {
    QHash<QString, int> result;
    withDb(
        [&result](QSqlDatabase &db, QString *) {
            QSqlQuery query(db);
            query.setForwardOnly(true);
            if (!query.exec(QStringLiteral(
                    "SELECT path, quarter_turns FROM rotation_overrides"))) {
                return false;
            }
            while (query.next()) {
                const QString path = query.value(0).toString();
                const int turns = ((query.value(1).toInt() % 4) + 4) % 4;
                if (!path.isEmpty() && turns != 0) result.insert(path, turns);
            }
            return true;
        },
        nullptr);
    return result;
}

bool Database::setFavorite(const QString &path, bool favorite,
                           QString *errorOut) const {
    return withDb(
        [&path, favorite](QSqlDatabase &db, QString *errorOut) {
            QSqlQuery query(db);
            if (favorite) {
                if (!query.prepare(QStringLiteral(
                        "INSERT OR REPLACE INTO favorites (path, added_at) "
                        "VALUES (?, ?)"))) {
                    if (errorOut) *errorOut = query.lastError().text();
                    return false;
                }
                query.addBindValue(path);
                query.addBindValue(QVariant::fromValue<qlonglong>(
                    QDateTime::currentMSecsSinceEpoch()));
            } else {
                if (!query.prepare(QStringLiteral(
                        "DELETE FROM favorites WHERE path = ?"))) {
                    if (errorOut) *errorOut = query.lastError().text();
                    return false;
                }
                query.addBindValue(path);
            }
            if (!query.exec()) {
                if (errorOut) *errorOut = query.lastError().text();
                return false;
            }
            return true;
        },
        errorOut);
}

bool Database::saveNotes(const QString &path, const QStringList &tags,
                         const QString &comment, QString *errorOut) const {
    QStringList cleanTags;
    for (const QString &raw : tags) {
        const QString tag = raw.trimmed();
        if (!tag.isEmpty() && !cleanTags.contains(tag)) cleanTags.append(tag);
    }
    const QString cleanComment = comment.trimmed();
    return withDb(
        [&path, &cleanTags, &cleanComment](QSqlDatabase &db,
                                          QString *errorOut) {
            QSqlQuery query(db);
            if (cleanTags.isEmpty() && cleanComment.isEmpty()) {
                if (!query.prepare(QStringLiteral(
                        "DELETE FROM notes WHERE path = ?"))) {
                    if (errorOut) *errorOut = query.lastError().text();
                    return false;
                }
                query.addBindValue(path);
            } else {
                if (!query.prepare(QStringLiteral(
                        "INSERT OR REPLACE INTO notes (path, tags, comment) "
                        "VALUES (?, ?, ?)"))) {
                    if (errorOut) *errorOut = query.lastError().text();
                    return false;
                }
                query.addBindValue(path);
                query.addBindValue(cleanTags.join(QLatin1Char(',')));
                query.addBindValue(cleanComment);
            }
            if (!query.exec()) {
                if (errorOut) *errorOut = query.lastError().text();
                return false;
            }
            return true;
        },
        errorOut);
}

bool Database::setDateOverride(const QString &path, qint64 dateTaken,
                               bool hasValue, QString *errorOut) const {
    return withDb(
        [&path, dateTaken, hasValue](QSqlDatabase &db, QString *errorOut) {
            QSqlQuery query(db);
            if (!hasValue) {
                if (!query.prepare(QStringLiteral(
                        "DELETE FROM date_overrides WHERE path = ?"))) {
                    if (errorOut) *errorOut = query.lastError().text();
                    return false;
                }
                query.addBindValue(path);
            } else {
                if (!query.prepare(QStringLiteral(
                        "INSERT OR REPLACE INTO date_overrides "
                        "(path, date_taken) VALUES (?, ?)"))) {
                    if (errorOut) *errorOut = query.lastError().text();
                    return false;
                }
                query.addBindValue(path);
                query.addBindValue(QVariant::fromValue<qlonglong>(dateTaken));
            }
            if (!query.exec()) {
                if (errorOut) *errorOut = query.lastError().text();
                return false;
            }
            return true;
        },
        errorOut);
}

bool Database::setRotationOverride(const QString &path, int quarterTurns,
                                   QString *errorOut) const {
    const int turns = ((quarterTurns % 4) + 4) % 4;
    return withDb(
        [&path, turns](QSqlDatabase &db, QString *errorOut) {
            QSqlQuery query(db);
            if (turns == 0) {
                if (!query.prepare(QStringLiteral(
                        "DELETE FROM rotation_overrides WHERE path = ?"))) {
                    if (errorOut) *errorOut = query.lastError().text();
                    return false;
                }
                query.addBindValue(path);
            } else {
                if (!query.prepare(QStringLiteral(
                        "INSERT OR REPLACE INTO rotation_overrides "
                        "(path, quarter_turns) VALUES (?, ?)"))) {
                    if (errorOut) *errorOut = query.lastError().text();
                    return false;
                }
                query.addBindValue(path);
                query.addBindValue(turns);
            }
            if (!query.exec()) {
                if (errorOut) *errorOut = query.lastError().text();
                return false;
            }
            return true;
        },
        errorOut);
}
