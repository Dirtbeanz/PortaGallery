#include "appimage.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSet>
#include <QTextStream>

namespace {

int fail(const QString &message)
{
    QTextStream(stderr) << "makeappdir: " << message << '\n';
    return 1;
}

bool writeTextFile(const QString &path, const QByteArray &data, bool executable)
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    if (file.write(data) != data.size())
        return false;
    file.close();
    if (executable) {
        return QFile::setPermissions(path,
                                     QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                         | QFileDevice::ExeOwner | QFileDevice::ReadGroup
                                         | QFileDevice::ExeGroup | QFileDevice::ReadOther
                                         | QFileDevice::ExeOther);
    }
    return true;
}

bool copyFile(const QString &source, const QString &target)
{
    if (!QDir().mkpath(QFileInfo(target).absolutePath()))
        return false;
    if (QFile::exists(target) && !QFile::remove(target))
        return false;
    return QFile::copy(source, target);
}

QVector<AppImage::LddEntry> runLdd(const QString &elf, QString *error)
{
    QProcess process;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.remove(QStringLiteral("LD_LIBRARY_PATH"));
    env.remove(QStringLiteral("LD_PRELOAD"));
    process.setProcessEnvironment(env);
    process.start(QStringLiteral("ldd"), {elf});
    if (!process.waitForFinished(30000) || process.exitStatus() != QProcess::NormalExit
        || process.exitCode() != 0) {
        *error = QStringLiteral("ldd failed for %1: %2")
                     .arg(elf, QString::fromLocal8Bit(process.readAllStandardError()).trimmed());
        return {};
    }
    return AppImage::parseLdd(QString::fromLocal8Bit(process.readAllStandardOutput()));
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QString appDir;
    QString pluginDir;
    QString iconPath;
    const QStringList args = QCoreApplication::arguments();
    for (int i = 1; i < args.size(); ++i) {
        if (args[i] == QLatin1String("--appdir") && i + 1 < args.size())
            appDir = args[++i];
        else if (args[i] == QLatin1String("--plugin-dir") && i + 1 < args.size())
            pluginDir = args[++i];
        else if (args[i] == QLatin1String("--icon") && i + 1 < args.size())
            iconPath = args[++i];
        else
            return fail(QStringLiteral("unknown argument: %1").arg(args[i]));
    }
    if (appDir.isEmpty() || pluginDir.isEmpty() || iconPath.isEmpty())
        return fail(QStringLiteral("usage: portagallery_makeappdir --appdir DIR --plugin-dir DIR --icon FILE"));
    if (!QFileInfo(iconPath).isFile())
        return fail(QStringLiteral("icon not found: %1").arg(iconPath));

    const QString binary = QDir(appDir).filePath(AppImage::binaryPathInAppDir());
    if (!QFileInfo(binary).isFile())
        return fail(QStringLiteral("binary not found: %1 (install the app first)").arg(binary));

    const QByteArray desktop = AppImage::desktopEntry().toUtf8();
    if (!writeTextFile(QDir(appDir).filePath(QStringLiteral("portagallery.desktop")), desktop, false)
        || !writeTextFile(QDir(appDir).filePath(QStringLiteral("usr/share/applications/portagallery.desktop")),
                          desktop, false))
        return fail(QStringLiteral("could not write desktop entry"));
    if (!writeTextFile(QDir(appDir).filePath(QStringLiteral("AppRun")),
                       AppImage::appRunScript().toUtf8(), true))
        return fail(QStringLiteral("could not write AppRun"));

    const QString icon = QDir(appDir).filePath(QStringLiteral("portagallery.png"));
    if (!copyFile(iconPath, icon)
        || !copyFile(iconPath, QDir(appDir).filePath(
                                   QStringLiteral("usr/share/icons/hicolor/512x512/apps/portagallery.png"))))
        return fail(QStringLiteral("could not copy icon"));
    QFile::remove(QDir(appDir).filePath(QStringLiteral(".DirIcon")));
    if (!QFile::link(QStringLiteral("portagallery.png"), QDir(appDir).filePath(QStringLiteral(".DirIcon"))))
        return fail(QStringLiteral("could not create .DirIcon link"));

    QList<QString> pending;
    pending << binary;
    int pluginCount = 0;
    int platformCount = 0;
    for (const QString &subdir : AppImage::pluginSubdirs()) {
        const QDir sourceDir(QDir(pluginDir).filePath(subdir));
        if (!sourceDir.exists())
            continue;
        const QStringList names = sourceDir.entryList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
        for (const QString &name : AppImage::pluginFilesToCopy(subdir, names)) {
            const QString target = QDir(appDir).filePath(AppImage::pluginPathInAppDir(subdir, name));
            if (!copyFile(sourceDir.filePath(name), target))
                return fail(QStringLiteral("could not copy plugin %1").arg(name));
            pending << target;
            pluginCount++;
            if (subdir == QLatin1String("platforms"))
                platformCount++;
        }
    }
    if (platformCount == 0)
        return fail(QStringLiteral("no Qt platform plugin (libqxcb.so or libqwayland.so) in %1/platforms")
                        .arg(pluginDir));

    QSet<QString> copied;
    int libraryCount = 0;
    while (!pending.isEmpty()) {
        const QString elf = pending.takeFirst();
        QString error;
        const QVector<AppImage::LddEntry> entries = runLdd(elf, &error);
        if (!error.isEmpty())
            return fail(error);
        QStringList missing;
        for (const AppImage::LddEntry &entry : entries) {
            if (!entry.found)
                missing << entry.name;
        }
        if (!missing.isEmpty()) {
            return fail(QStringLiteral("%1 is missing dependencies: %2")
                            .arg(elf, missing.join(QStringLiteral(", "))));
        }
        for (const AppImage::LddEntry &entry : entries) {
            if (!AppImage::shouldBundleLibrary(entry.name) || copied.contains(entry.name))
                continue;
            const QFileInfo info(entry.path);
            const QString source = info.canonicalFilePath().isEmpty() ? entry.path : info.canonicalFilePath();
            const QString target = QDir(appDir).filePath(AppImage::libraryPathInAppDir(entry.name));
            if (!copyFile(source, target))
                return fail(QStringLiteral("could not copy library %1 from %2").arg(entry.name, source));
            copied.insert(entry.name);
            pending << target;
            libraryCount++;
        }
    }

    QTextStream(stdout) << "makeappdir: copied " << pluginCount << " Qt plugin(s) and "
                        << libraryCount << " shared librar" << (libraryCount == 1 ? "y" : "ies") << '\n';
    return 0;
}
