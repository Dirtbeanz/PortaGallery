#pragma once

#include <QString>
#include <optional>

/**
 * Import and export rules from the spec:
 * import copies files and stamps the copy with the capture date;
 * export never overwrites an existing file.
 */
namespace PhotoTransfer {

/** Copies [sourcePath] into the library (optionally a subfolder). Null on failure. */
std::optional<QString> importFile(const QString &libraryRoot, const QString &sourcePath,
                                  const QString &subFolder = {});

/** Copies [sourcePath] into [targetDir] with a unique name. Null on failure. */
std::optional<QString> exportFile(const QString &sourcePath, const QString &targetDir);

} // namespace PhotoTransfer
