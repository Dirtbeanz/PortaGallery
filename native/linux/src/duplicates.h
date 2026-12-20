#pragma once

#include "scanner.h"

#include <QByteArray>
#include <QString>
#include <QVector>
#include <functional>
#include <optional>

/**
 * Duplicate rules from the spec: group by exact file size, then compare
 * FNV-1a 64-bit hashes of the first 64 KB and last 64 KB.
 * Same signature format as Android DuplicateFinder and Flutter DuplicateService.
 */
namespace DuplicateFinder {

constexpr int kChunk = 65536;

/** FNV-1a 64-bit hash, lowercase hex without padding. */
QString fnv1a64(const QByteArray &bytes);

/** Returns "length_headhash_tailhash", or nullopt when the file cannot be read. */
std::optional<QString> signature(const QString &path);

/** Finds duplicate groups, newest groups first (largest group first). */
QVector<QVector<PhotoItem>> findDuplicates(const QVector<PhotoItem> &photos,
                                           const std::function<void(int, int)> &onProgress = {});

} // namespace DuplicateFinder
