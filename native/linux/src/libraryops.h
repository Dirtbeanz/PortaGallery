#pragma once

#include "database.h"

#include <QString>
#include <functional>
#include <optional>

/** File actions used by the viewer. Rules match TrashManager on Android. */
namespace LibraryOps {

/** Name inside .trash: "<stamp>_<name>", then "<stamp>_<n>_<name>" on clash. */
QString uniqueTrashName(const QString &name, qint64 stampMs,
                        const std::function<bool(const QString &)> &exists);

/** Moves a photo to <libraryRoot>/.trash and returns its trash entry. */
std::optional<TrashEntry> trashPhoto(const QString &libraryRoot, const QString &photoPath, qint64 nowMs);

} // namespace LibraryOps
