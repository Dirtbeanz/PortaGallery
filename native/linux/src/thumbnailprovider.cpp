#include "thumbnailprovider.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QImage>
#include <QImageReader>
#include <QImageWriter>
#include <QProcess>
#include <QStandardPaths>
#include <QStringList>
#include <QUuid>
#include <QUrl>
#include <QtConcurrent>
#include <QtGlobal>

namespace {
constexpr int kThumbnailSize = 384;
constexpr int kMaxParallelJobs = 3;
}

ThumbnailProvider::ThumbnailProvider(const QString &cacheDir, QObject *parent)
    : QObject(parent),
      m_cacheDir(cacheDir),
      m_semaphore(std::make_shared<QSemaphore>(kMaxParallelJobs)) {
    QDir().mkpath(m_cacheDir);
}

QString ThumbnailProvider::cacheKey(const QString &path, qint64 sizeBytes,
                                    qint64 modifiedAt) {
    const QString raw =
        path + QLatin1Char('|') + QString::number(sizeBytes) +
        QLatin1Char('|') + QString::number(modifiedAt);
    quint32 hash = 0x811c9dc5u;
    for (const QChar ch : raw) {
        hash ^= static_cast<quint32>(ch.unicode());
        hash *= 0x01000193u;
    }
    return QString::number(hash, 16);
}

QString ThumbnailProvider::requestThumbnail(const QString &photoPath,
                                            double sizeBytes,
                                            double modifiedAt, bool isVideo) {
    if (photoPath.isEmpty()) return {};
    const QString key = cacheKey(photoPath, static_cast<qint64>(sizeBytes),
                                 static_cast<qint64>(modifiedAt));
    const QString cacheFile =
        QDir(m_cacheDir).filePath(key + QStringLiteral(".jpg"));
    const QFileInfo cacheInfo(cacheFile);
    if (cacheInfo.exists() && cacheInfo.size() > 0) {
        return QUrl::fromLocalFile(cacheFile).toString();
    }
    if (m_pending.contains(key) || m_failed.contains(key)) return {};

    m_pending.insert(key);
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this,
            [this, watcher, key, photoPath]() {
                const QString result = watcher->result();
                watcher->deleteLater();
                m_pending.remove(key);
                if (result.isEmpty()) {
                    m_failed.insert(key);
                    return;
                }
                emit thumbnailReady(photoPath,
                                    QUrl::fromLocalFile(result).toString());
            });

    const auto semaphore = m_semaphore;
    watcher->setFuture(QtConcurrent::run(
        [semaphore, photoPath, cacheFile, isVideo]() -> QString {
            semaphore->acquire();
            const QString result =
                generateThumbnail(photoPath, cacheFile, isVideo);
            semaphore->release();
            return result;
        }));
    return {};
}

QString ThumbnailProvider::generateThumbnail(const QString &photoPath,
                                             const QString &cacheFile,
                                             bool isVideo) {
    QDir().mkpath(QFileInfo(cacheFile).absolutePath());
    const QString tempPath =
        cacheFile + QLatin1Char('.') +
        QUuid::createUuid().toString(QUuid::WithoutBraces) +
        QStringLiteral(".tmp.jpg");

    bool ok = false;
    if (isVideo) {
        const QString ffmpeg =
            QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
        if (!ffmpeg.isEmpty()) {
            QProcess process;
            const QStringList args = {
                QStringLiteral("-nostdin"),
                QStringLiteral("-hide_banner"),
                QStringLiteral("-loglevel"),
                QStringLiteral("error"),
                QStringLiteral("-threads"),
                QStringLiteral("1"),
                QStringLiteral("-ss"),
                QStringLiteral("1"),
                QStringLiteral("-i"),
                photoPath,
                QStringLiteral("-frames:v"),
                QStringLiteral("1"),
                QStringLiteral("-an"),
                QStringLiteral("-vf"),
                QStringLiteral("scale=w='min(384,iw)':h='min(384,ih)':force_original_aspect_ratio=decrease"),
                QStringLiteral("-threads"),
                QStringLiteral("1"),
                QStringLiteral("-q:v"),
                QStringLiteral("5"),
                QStringLiteral("-y"),
                tempPath,
            };
            process.start(ffmpeg, args);
            if (process.waitForStarted(5000)) {
                if (!process.waitForFinished(20000)) {
                    process.kill();
                    process.waitForFinished(2000);
                } else if (process.exitStatus() == QProcess::NormalExit &&
                           process.exitCode() == 0) {
                    const QFileInfo outInfo(tempPath);
                    ok = outInfo.exists() && outInfo.size() > 0;
                }
            }
        }
    } else {
        QImageReader reader(photoPath);
        reader.setAutoTransform(true);
        const QSize original = reader.size();
        if (original.isValid() && original.width() > 0 && original.height() > 0) {
            QSize target = original.scaled(kThumbnailSize, kThumbnailSize,
                                           Qt::KeepAspectRatio);
            target.setWidth(qMax(1, target.width()));
            target.setHeight(qMax(1, target.height()));
            reader.setScaledSize(target);
            QImage image = reader.read();
            if (!image.isNull()) {
                if (image.width() > kThumbnailSize ||
                    image.height() > kThumbnailSize) {
                    image = image.scaled(kThumbnailSize, kThumbnailSize,
                                         Qt::KeepAspectRatio,
                                         Qt::SmoothTransformation);
                }
                QImageWriter writer(tempPath, "jpg");
                writer.setQuality(80);
                if (writer.write(image)) ok = true;
            }
        }
    }

    if (!ok) {
        QFile::remove(tempPath);
        return {};
    }
    QFile::remove(cacheFile);
    if (!QFile::rename(tempPath, cacheFile)) {
        QFile::remove(tempPath);
        return {};
    }
    return cacheFile;
}
