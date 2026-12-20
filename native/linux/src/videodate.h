#pragma once

#include <QByteArray>
#include <QString>
#include <optional>

/** Reads the creation date from an MP4/MOV `mvhd` box. Matches the Flutter
 *  readVideoDateQuick: scans the first and last 256 KB. */
namespace VideoDate {

/** Parses one window of bytes. Returns Unix milliseconds, or nullopt. */
std::optional<qint64> parseCreationTime(const QByteArray &window);

/** Scans the first and last 256 KB of [path]. */
std::optional<qint64> readDateTaken(const QString &path);

} // namespace VideoDate
