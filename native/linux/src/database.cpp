#include "database.h"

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
                    insert.bindValue(7, photo.dateTaken >= 0
                                            ? QVariant::fromValue<qlonglong>(photo.dateTaken)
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
