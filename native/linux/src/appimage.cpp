#include "appimage.h"

#include <QSet>

namespace {

QString baseName(const QString &path)
{
    const int slash = path.lastIndexOf(QLatin1Char('/'));
    return slash >= 0 ? path.mid(slash + 1) : path;
}

} // namespace

QString AppImage::desktopEntry()
{
    return QStringLiteral(
        "[Desktop Entry]\n"
        "Version=1.0\n"
        "Type=Application\n"
        "Name=PortaGallery\n"
        "Comment=View and manage photos on your external drive\n"
        "Exec=portagallery\n"
        "Icon=portagallery\n"
        "Categories=Graphics;Photography;Viewer;\n"
        "Terminal=false\n"
        "StartupWMClass=portagallery\n");
}

QString AppImage::appRunScript()
{
    return QStringLiteral(
        "#!/bin/sh\n"
        "HERE=\"$(dirname \"$(readlink -f \"$0\")\")\"\n"
        "export PATH=\"$HERE/usr/bin:$PATH\"\n"
        "export LD_LIBRARY_PATH=\"$HERE/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}\"\n"
        "export QT_PLUGIN_PATH=\"$HERE/usr/plugins\"\n"
        "export QT_QPA_PLATFORM_PLUGIN_PATH=\"$HERE/usr/plugins/platforms\"\n"
        "exec \"$HERE/usr/bin/portagallery\" \"$@\"\n");
}

QStringList AppImage::pluginSubdirs()
{
    return {QStringLiteral("platforms"),
            QStringLiteral("xcbglintegrations"),
            QStringLiteral("wayland-graphics-integration-client"),
            QStringLiteral("wayland-shell-integration"),
            QStringLiteral("imageformats"),
            QStringLiteral("tls")};
}

QStringList AppImage::pluginFilesToCopy(const QString &subdir, const QStringList &fileNames)
{
    QStringList selected;
    for (const QString &name : fileNames) {
        if (!name.endsWith(QLatin1String(".so")))
            continue;
        bool take = false;
        if (subdir == QLatin1String("platforms")) {
            take = name == QLatin1String("libqxcb.so") || name == QLatin1String("libqwayland.so");
        } else if (subdir == QLatin1String("xcbglintegrations")
                   || subdir == QLatin1String("wayland-graphics-integration-client")
                   || subdir == QLatin1String("wayland-shell-integration")) {
            take = true;
        } else if (subdir == QLatin1String("imageformats")) {
            // Qt's own format plugins only; skip KDE kimg_* and the PDF plugin.
            take = name.startsWith(QLatin1String("libq")) && name != QLatin1String("libqpdf.so");
        } else if (subdir == QLatin1String("tls")) {
            take = name == QLatin1String("libqopensslbackend.so");
        }
        if (take)
            selected << name;
    }
    selected.sort();
    return selected;
}

bool AppImage::shouldBundleLibrary(const QString &libraryName)
{
    static const QSet<QString> excluded = {
        QStringLiteral("linux-vdso.so.1"),
        QStringLiteral("ld-linux.so.2"),
        QStringLiteral("ld-linux-x86-64.so.2"),
        QStringLiteral("ld-linux-aarch64.so.1"),
        QStringLiteral("ld-linux-armhf.so.3"),
        QStringLiteral("libc.so.6"),
        QStringLiteral("libm.so.6"),
        QStringLiteral("libmvec.so.1"),
        QStringLiteral("libdl.so.2"),
        QStringLiteral("libpthread.so.0"),
        QStringLiteral("librt.so.1"),
        QStringLiteral("libresolv.so.2"),
        QStringLiteral("libutil.so.1"),
        QStringLiteral("libnsl.so.1"),
        QStringLiteral("libanl.so.1"),
        QStringLiteral("libBrokenLocale.so.1"),
        QStringLiteral("libthread_db.so.1"),
        QStringLiteral("libcidn.so.1"),
        QStringLiteral("libGL.so.1"),
        QStringLiteral("libEGL.so.1"),
        QStringLiteral("libGLU.so.1"),
        QStringLiteral("libGLX.so.0"),
        QStringLiteral("libOpenGL.so.0"),
        QStringLiteral("libGLdispatch.so.0"),
        QStringLiteral("libglapi.so.0"),
        QStringLiteral("libdrm.so.2"),
        QStringLiteral("libgbm.so.1"),
        QStringLiteral("libvulkan.so.1"),
    };
    const QString name = baseName(libraryName);
    if (excluded.contains(name))
        return false;
    if (name.startsWith(QLatin1String("libnss_")) && name.endsWith(QLatin1String(".so.2")))
        return false;
    if (name.startsWith(QLatin1String("libdrm_")))
        return false;
    if (name.startsWith(QLatin1String("libnvidia-")))
        return false;
    return true;
}

QVector<AppImage::LddEntry> AppImage::parseLdd(const QString &output)
{
    QVector<LddEntry> entries;
    const QStringList lines = output.split(QLatin1Char('\n'));
    for (const QString &rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty())
            continue;
        const int address = line.lastIndexOf(QLatin1String(" (0x"));
        const QString body = address > 0 ? line.left(address).trimmed() : line;
        const int arrow = body.indexOf(QLatin1String("=>"));
        if (arrow >= 0) {
            const QString name = body.left(arrow).trimmed();
            const QString target = body.mid(arrow + 2).trimmed();
            if (name.isEmpty())
                continue;
            if (target == QLatin1String("not found")) {
                entries.push_back({name, QString(), false});
            } else if (target.startsWith(QLatin1Char('/'))) {
                entries.push_back({name, target, true});
            }
        } else if (body.startsWith(QLatin1Char('/'))) {
            const QString name = baseName(body);
            if (!name.isEmpty())
                entries.push_back({name, body, true});
        }
    }
    return entries;
}

QString AppImage::binaryPathInAppDir()
{
    return QStringLiteral("usr/bin/") + QLatin1String(AppName);
}

QString AppImage::libraryPathInAppDir(const QString &soname)
{
    return QStringLiteral("usr/lib/") + soname;
}

QString AppImage::pluginPathInAppDir(const QString &subdir, const QString &fileName)
{
    return QStringLiteral("usr/plugins/") + subdir + QLatin1Char('/') + fileName;
}
