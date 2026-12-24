cmake_minimum_required(VERSION 3.21)

project(portagallery VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets OpenGLWidgets Concurrent Test Network)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SQLITE3 REQUIRED IMPORTED_TARGET sqlite3)
pkg_check_modules(MPV REQUIRED IMPORTED_TARGET mpv)

add_library(portagallery_core STATIC
    src/appimage.h
    src/appimage.cpp
    src/apppaths.h
    src/apppaths.cpp
    src/configstore.h
    src/configstore.cpp
    src/database.h
    src/database.cpp
    src/diagnostics.h
    src/diagnostics.cpp
    src/duplicates.h
    src/duplicates.cpp
    src/exif.h
    src/exif.cpp
    src/gps.h
    src/gps.cpp
    src/gridlayout.h
    src/gridlayout.cpp
    src/librarymodel.h
    src/librarymodel.cpp
    src/libraryops.h
    src/libraryops.cpp
    src/mapclusters.h
    src/mapclusters.cpp
    src/mapprojection.h
    src/mapprojection.cpp
    src/mediatypes.h
    src/mediatypes.cpp
    src/nativecache.h
    src/nativecache.cpp
    src/organize.h
    src/organize.cpp
    src/photoinfo.h
    src/photoinfo.cpp
    src/report.h
    src/report.cpp
    src/viewerstate.h
    src/viewerstate.cpp
    src/videoplayer.h
    src/videoplayer.cpp
    src/scanner.h
    src/scanner.cpp
    src/shortcuts.h
    src/shortcuts.cpp
    src/thumbnails.h
    src/thumbnails.cpp
    src/transfer.h
    src/transfer.cpp
    src/videodate.h
    src/videodate.cpp
)
target_include_directories(portagallery_core PUBLIC src)
target_link_libraries(portagallery_core PUBLIC Qt6::Core Qt6::Gui Qt6::Concurrent PkgConfig::SQLITE3)

qt_add_executable(portagallery
    src/main.cpp
    src/mainwindow.h
    src/mainwindow.cpp
    src/mapview.h
    src/mapview.cpp
    src/photogridview.h
    src/photogridview.cpp
    src/theme.h
    src/theme.cpp
    src/viewerwidget.h
    src/viewerwidget.cpp
    src/videowidget.h
    src/videowidget.cpp
)
target_link_libraries(portagallery PRIVATE portagallery_core Qt6::Widgets Qt6::OpenGLWidgets Qt6::Concurrent Qt6::Network PkgConfig::MPV)
set_target_properties(portagallery PROPERTIES INSTALL_RPATH "$ORIGIN/../lib")

qt_add_executable(portagallery_makeappdir tools/makeappdir.cpp)
target_link_libraries(portagallery_makeappdir PRIVATE portagallery_core)

install(TARGETS portagallery RUNTIME DESTINATION bin)

enable_testing()

function(add_qt_test name)
    qt_add_executable(${name} tests/${name}.cpp)
    target_include_directories(${name} PRIVATE tests)
    target_link_libraries(${name} PRIVATE portagallery_core Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

add_qt_test(tst_appimage)
add_qt_test(tst_apppaths)
add_qt_test(tst_configstore)
add_qt_test(tst_database)
add_qt_test(tst_diagnostics)
add_qt_test(tst_duplicates)
add_qt_test(tst_exif)
add_qt_test(tst_gps)
add_qt_test(tst_gridlayout)
add_qt_test(tst_librarymodel)
add_qt_test(tst_libraryops)
add_qt_test(tst_mapclusters)
add_qt_test(tst_mapprojection)
add_qt_test(tst_nativecache)
add_qt_test(tst_organize)
add_qt_test(tst_performance)
qt_add_executable(tst_photogrid tests/tst_photogrid.cpp src/photogridview.cpp src/theme.cpp)
target_include_directories(tst_photogrid PRIVATE tests)
target_link_libraries(tst_photogrid PRIVATE portagallery_core Qt6::Widgets Qt6::Test)
add_test(NAME tst_photogrid COMMAND tst_photogrid)
set_tests_properties(tst_photogrid PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
add_qt_test(tst_photoinfo)
add_qt_test(tst_report)
add_qt_test(tst_scanner)
add_qt_test(tst_shortcuts)
add_qt_test(tst_thumbnails)
add_qt_test(tst_transfer)
add_qt_test(tst_videodate)
add_qt_test(tst_videoplayer)
add_qt_test(tst_viewerstate)
