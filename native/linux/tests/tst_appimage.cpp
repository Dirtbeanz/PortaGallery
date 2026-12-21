#include "appimage.h"

#include <QtTest>

class TestAppImage : public QObject {
    Q_OBJECT

private slots:
    void desktopEntryMatchesApp();
    void appRunSetsBundleEnvironment();
    void selectsQtPlugins();
    void excludesSystemLibraries();
    void parsesLddOutput();
    void buildsAppDirPaths();
};

void TestAppImage::desktopEntryMatchesApp()
{
    const QString desktop = AppImage::desktopEntry();
    QVERIFY(desktop.startsWith(QStringLiteral("[Desktop Entry]\n")));
    QVERIFY(desktop.contains(QStringLiteral("Type=Application\n")));
    QVERIFY(desktop.contains(QStringLiteral("Name=PortaGallery\n")));
    QVERIFY(desktop.contains(QStringLiteral("Exec=portagallery\n")));
    QVERIFY(desktop.contains(QStringLiteral("Icon=portagallery\n")));
    QVERIFY(desktop.contains(QStringLiteral("Categories=Graphics;Photography;Viewer;\n")));
    QVERIFY(desktop.contains(QStringLiteral("Terminal=false\n")));
    QVERIFY(desktop.contains(QStringLiteral("StartupWMClass=portagallery\n")));
    QVERIFY(desktop.endsWith(QLatin1Char('\n')));
}

void TestAppImage::appRunSetsBundleEnvironment()
{
    const QString script = AppImage::appRunScript();
    QVERIFY(script.startsWith(QStringLiteral("#!/bin/sh\n")));
    QVERIFY(script.contains(QStringLiteral("LD_LIBRARY_PATH=\"$HERE/usr/lib")));
    QVERIFY(script.contains(QStringLiteral("QT_PLUGIN_PATH=\"$HERE/usr/plugins\"")));
    QVERIFY(script.contains(QStringLiteral("QT_QPA_PLATFORM_PLUGIN_PATH=\"$HERE/usr/plugins/platforms\"")));
    QVERIFY(script.endsWith(QStringLiteral("exec \"$HERE/usr/bin/portagallery\" \"$@\"\n")));
}

void TestAppImage::selectsQtPlugins()
{
    const QStringList subdirs = AppImage::pluginSubdirs();
    QVERIFY(subdirs.contains(QStringLiteral("platforms")));
    QVERIFY(subdirs.contains(QStringLiteral("xcbglintegrations")));
    QVERIFY(subdirs.contains(QStringLiteral("wayland-graphics-integration-client")));
    QVERIFY(subdirs.contains(QStringLiteral("wayland-shell-integration")));
    QVERIFY(subdirs.contains(QStringLiteral("imageformats")));
    QVERIFY(subdirs.contains(QStringLiteral("tls")));
    QVERIFY(!subdirs.contains(QStringLiteral("wayland-decoration-client")));
    QVERIFY(!subdirs.contains(QStringLiteral("sqldrivers")));

    QCOMPARE(AppImage::pluginFilesToCopy(
                 QStringLiteral("platforms"),
                 {QStringLiteral("libqoffscreen.so"), QStringLiteral("libqxcb.so"),
                  QStringLiteral("libqwayland.so"), QStringLiteral("libqminimal.so")}),
             QStringList({QStringLiteral("libqwayland.so"), QStringLiteral("libqxcb.so")}));
    QCOMPARE(AppImage::pluginFilesToCopy(
                 QStringLiteral("xcbglintegrations"),
                 {QStringLiteral("libqxcb-glx-integration.so"),
                  QStringLiteral("libqxcb-egl-integration.so"), QStringLiteral("README")}),
             QStringList({QStringLiteral("libqxcb-egl-integration.so"),
                          QStringLiteral("libqxcb-glx-integration.so")}));
    QCOMPARE(AppImage::pluginFilesToCopy(
                 QStringLiteral("wayland-shell-integration"),
                 {QStringLiteral("libxdg-shell.so"), QStringLiteral("libqt-shell.so")}),
             QStringList({QStringLiteral("libqt-shell.so"), QStringLiteral("libxdg-shell.so")}));
    QCOMPARE(AppImage::pluginFilesToCopy(
                 QStringLiteral("imageformats"),
                 {QStringLiteral("libqjpeg.so"), QStringLiteral("libqsvg.so"),
                  QStringLiteral("libqpdf.so"), QStringLiteral("kimg_heic.so"),
                  QStringLiteral("libqgif.so.6")}),
             QStringList({QStringLiteral("libqjpeg.so"), QStringLiteral("libqsvg.so")}));
    QCOMPARE(AppImage::pluginFilesToCopy(
                 QStringLiteral("tls"),
                 {QStringLiteral("libqopensslbackend.so"), QStringLiteral("libqcertonlybackend.so")}),
             QStringList({QStringLiteral("libqopensslbackend.so")}));
    QVERIFY(AppImage::pluginFilesToCopy(QStringLiteral("sqldrivers"),
                                        {QStringLiteral("libqsqlite.so")})
                .isEmpty());
}

void TestAppImage::excludesSystemLibraries()
{
    for (const QString &name : {QStringLiteral("libc.so.6"), QStringLiteral("libm.so.6"),
                                QStringLiteral("libpthread.so.0"), QStringLiteral("libdl.so.2"),
                                QStringLiteral("librt.so.1"), QStringLiteral("libresolv.so.2"),
                                QStringLiteral("ld-linux-x86-64.so.2"),
                                QStringLiteral("linux-vdso.so.1"), QStringLiteral("libGL.so.1"),
                                QStringLiteral("libEGL.so.1"), QStringLiteral("libGLX.so.0"),
                                QStringLiteral("libOpenGL.so.0"), QStringLiteral("libGLdispatch.so.0"),
                                QStringLiteral("libGLU.so.1"), QStringLiteral("libdrm.so.2"),
                                QStringLiteral("libgbm.so.1"), QStringLiteral("libvulkan.so.1"),
                                QStringLiteral("libnss_files.so.2"),
                                QStringLiteral("libdrm_intel.so.1"),
                                QStringLiteral("libnvidia-glcore.so.550.54")}) {
        QVERIFY2(!AppImage::shouldBundleLibrary(name), qPrintable(name));
    }
    for (const QString &name : {QStringLiteral("libQt6Core.so.6"), QStringLiteral("libQt6Widgets.so.6"),
                                QStringLiteral("libmpv.so.2"), QStringLiteral("libavcodec.so.63"),
                                QStringLiteral("libxcb.so.1"), QStringLiteral("libX11.so.6"),
                                QStringLiteral("libstdc++.so.6"), QStringLiteral("libgcc_s.so.1"),
                                QStringLiteral("/usr/lib/libsqlite3.so.0")}) {
        QVERIFY2(AppImage::shouldBundleLibrary(name), qPrintable(name));
    }
}

void TestAppImage::parsesLddOutput()
{
    const QString output = QStringLiteral(
        "\tlinux-vdso.so.1 (0x00007ffd5c3f6000)\n"
        "\tlibQt6Core.so.6 => /usr/lib/libQt6Core.so.6 (0x00007f5d1a400000)\n"
        "\tlibmissing.so.1 => not found\n"
        "\t/lib64/ld-linux-x86-64.so.2 (0x00007f5d1b200000)\n"
        "\tlibmpv.so.2 => /usr/lib/libmpv.so.2 (0x00007f5d19000000)\n");
    const QVector<AppImage::LddEntry> entries = AppImage::parseLdd(output);
    QCOMPARE(entries.size(), 4);
    QCOMPARE(entries[0].name, QStringLiteral("libQt6Core.so.6"));
    QCOMPARE(entries[0].path, QStringLiteral("/usr/lib/libQt6Core.so.6"));
    QVERIFY(entries[0].found);
    QCOMPARE(entries[1].name, QStringLiteral("libmissing.so.1"));
    QVERIFY(entries[1].path.isEmpty());
    QVERIFY(!entries[1].found);
    QCOMPARE(entries[2].name, QStringLiteral("ld-linux-x86-64.so.2"));
    QVERIFY(entries[2].found);
    QCOMPARE(entries[3].name, QStringLiteral("libmpv.so.2"));
    QCOMPARE(entries[3].path, QStringLiteral("/usr/lib/libmpv.so.2"));
    QVERIFY(AppImage::parseLdd(QStringLiteral("statically linked\n")).isEmpty());
    QVERIFY(AppImage::parseLdd(QString()).isEmpty());
}

void TestAppImage::buildsAppDirPaths()
{
    QCOMPARE(AppImage::binaryPathInAppDir(), QStringLiteral("usr/bin/portagallery"));
    QCOMPARE(AppImage::libraryPathInAppDir(QStringLiteral("libmpv.so.2")),
             QStringLiteral("usr/lib/libmpv.so.2"));
    QCOMPARE(AppImage::pluginPathInAppDir(QStringLiteral("platforms"), QStringLiteral("libqxcb.so")),
             QStringLiteral("usr/plugins/platforms/libqxcb.so"));
}

QTEST_MAIN(TestAppImage)
#include "tst_appimage.moc"
