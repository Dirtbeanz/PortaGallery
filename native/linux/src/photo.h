#pragma once

#include <QString>
#include <QVariantMap>
#include <QVariant>
#include <QtGlobal>

struct Photo {
    QString path;
    QString name;
    QString album;
    qint64 sizeBytes = 0;
    qint64 modifiedAt = 0;
    bool isVideo = false;
    double aspectRatio = 1.0;
    qint64 dateTaken = -1;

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
        return map;
    }
};
