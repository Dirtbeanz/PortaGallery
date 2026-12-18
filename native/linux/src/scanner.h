#pragma once

#include <QList>
#include <QString>

#include "photo.h"

struct ScanResult {
    QList<Photo> photos;
    bool ok = false;
    QString error;
};

class Scanner {
public:
    static ScanResult scan(const QString &rootPath, bool showHidden);
    static double imageAspectRatio(const QString &path);
};
