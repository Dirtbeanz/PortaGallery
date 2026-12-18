#pragma once

#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <functional>

#include "photo.h"

class QSqlDatabase;

class Database {
public:
    explicit Database(const QString &dbPath);

    /// Load cached photos under root. Sets errorOut when the database fails.
    QList<Photo> loadPhotos(const QString &root,
                            QString *errorOut = nullptr) const;

    /// Replace the global photo cache in one transaction.
    bool replacePhotos(const QList<Photo> &photos,
                       QString *errorOut = nullptr) const;

    QSet<QString> loadFavorites() const;
    QHash<QString, PhotoNotes> loadNotes() const;
    QHash<QString, qint64> loadDateOverrides() const;
    QHash<QString, int> loadRotationOverrides() const;

    bool setFavorite(const QString &path, bool favorite,
                     QString *errorOut = nullptr) const;
    bool saveNotes(const QString &path, const QStringList &tags,
                   const QString &comment, QString *errorOut = nullptr) const;
    bool setDateOverride(const QString &path, qint64 dateTaken, bool hasValue,
                         QString *errorOut = nullptr) const;
    bool setRotationOverride(const QString &path, int quarterTurns,
                             QString *errorOut = nullptr) const;

private:
    bool withDb(const std::function<bool(QSqlDatabase &, QString *)> &fn,
                QString *errorOut) const;

    QString m_dbPath;
};
