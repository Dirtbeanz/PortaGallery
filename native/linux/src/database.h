#pragma once

#include <QList>
#include <QString>

#include "photo.h"

class Database {
public:
    explicit Database(const QString &dbPath);

    /// Load cached photos under root. Sets errorOut when the database fails.
    QList<Photo> loadPhotos(const QString &root,
                            QString *errorOut = nullptr) const;

    /// Replace the global photo cache in one transaction.
    bool replacePhotos(const QList<Photo> &photos,
                       QString *errorOut = nullptr) const;

private:
    QString m_dbPath;
};
