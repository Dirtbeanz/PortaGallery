#pragma once

#include <QMetaType>
#include <QString>
#include <QVector>
#include <optional>

struct PhotoItem {
    QString path;
    QString name;
    QString album; ///< Folder path relative to the library root, or empty at root.
    qint64 sizeBytes = 0;
    qint64 modifiedAtMs = 0;
    bool isVideo = false;
    double aspectRatio = 1.0;
    std::optional<qint64> dateTakenMs;
};
Q_DECLARE_METATYPE(PhotoItem)
Q_DECLARE_METATYPE(QVector<PhotoItem>)

/**
 * Walks a library folder and returns supported files. Rules: spec section 4.
 * Does not follow symlinks. Skips hidden names unless showHidden.
 * Skips folders with .nomedia unless showHidden. Always skips .trash at root.
 */
class Scanner {
public:
    explicit Scanner(bool showHidden = false);

    QVector<PhotoItem> scan(const QString &rootPath) const;

private:
    bool m_showHidden;
};
