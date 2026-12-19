#pragma once

#include <QSet>
#include <QString>

/** Supported media extensions. Must match the Flutter app (spec section 4). */
namespace MediaTypes {

const QSet<QString> &imageExtensions();
const QSet<QString> &videoExtensions();
const QSet<QString> &rawExtensions();

QString extensionOf(const QString &nameOrPath);
bool isSupported(const QString &nameOrPath);
bool isVideoPath(const QString &nameOrPath);
bool isRawPath(const QString &nameOrPath);

} // namespace MediaTypes
