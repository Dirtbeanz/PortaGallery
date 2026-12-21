#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

/**
 * Rules for the Linux AppImage bundle. Pure text and data, no file I/O.
 * See native/docs/native-spec.md, section 2.
 */
namespace AppImage {

constexpr auto AppName = "portagallery";

struct LddEntry {
    QString name;
    QString path;    // Empty when the library is not found.
    bool found = false;
};

QString desktopEntry();
QString appRunScript();

QStringList pluginSubdirs();
QStringList pluginFilesToCopy(const QString &subdir, const QStringList &fileNames);

bool shouldBundleLibrary(const QString &libraryName);
QVector<LddEntry> parseLdd(const QString &output);

QString binaryPathInAppDir();
QString libraryPathInAppDir(const QString &soname);
QString pluginPathInAppDir(const QString &subdir, const QString &fileName);

} // namespace AppImage
