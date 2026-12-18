#pragma once

#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVariant>
#include <QtGlobal>

struct PhotoNotes {
    QStringList tags;
    QString comment;
};

struct Photo {
    QString path;
    QString name;
    QString album;
    qint64 sizeBytes = 0;
    qint64 modifiedAt = 0;
    bool isVideo = false;
    double aspectRatio = 1.0;
    qint64 dateTaken = -1;
    qint64 exifDateTaken = -1;
    bool isFavorite = false;
    QStringList tags;
    QString comment;
    int rotation = 0;
    bool hasDateOverride = false;

    QVariantMap toVariantMap() const {
        QVariantMap map;
        map.insert(QStringLiteral("path"), path);
        map.insert(QStringLiteral("name"), name);
        map.insert(QStringLiteral("album"), album);
        map.insert(QStringLiteral("sizeBytes"), QVariant::fromValue<qlonglong>(sizeBytes));
        map.insert(QStringLiteral("modifiedAt"), QVariant::fromValue<qlonglong>(modifiedAt));
        map.insert(QStringLiteral("isVideo"), isVideo);
        map.insert(QStringLiteral("aspectRatio"), aspectRatio);
        map.insert(QStringLiteral("dateTaken"), QVariant::fromValue<qlonglong>(dateTaken));
        map.insert(QStringLiteral("exifDateTaken"),
                   QVariant::fromValue<qlonglong>(exifDateTaken));
        map.insert(QStringLiteral("isFavorite"), isFavorite);
        QVariantList tagList;
        tagList.reserve(tags.size());
        for (const QString &tag : tags) tagList.append(tag);
        map.insert(QStringLiteral("tags"), tagList);
        map.insert(QStringLiteral("comment"), comment);
        map.insert(QStringLiteral("rotation"), rotation);
        map.insert(QStringLiteral("hasDateOverride"), hasDateOverride);
        return map;
    }
};
