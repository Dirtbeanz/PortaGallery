#pragma once

#include <QObject>
#include <QSemaphore>
#include <QSet>
#include <QString>
#include <memory>

class ThumbnailProvider : public QObject {
    Q_OBJECT

public:
    explicit ThumbnailProvider(const QString &cacheDir, QObject *parent = nullptr);

    /// Returns a file URL when the thumbnail is already cached, otherwise
    /// starts one background job and returns an empty string. The
    /// thumbnailReady signal fires when the job finishes.
    Q_INVOKABLE QString requestThumbnail(const QString &photoPath,
                                         double sizeBytes,
                                         double modifiedAt,
                                         bool isVideo);

signals:
    void thumbnailReady(const QString &photoPath, const QString &fileUrl);

private:
    static QString cacheKey(const QString &path, qint64 sizeBytes,
                            qint64 modifiedAt);
    static QString generateThumbnail(const QString &photoPath,
                                     const QString &cacheFile, bool isVideo);

    QString m_cacheDir;
    QSet<QString> m_pending;
    QSet<QString> m_failed;
    std::shared_ptr<QSemaphore> m_semaphore;
};
