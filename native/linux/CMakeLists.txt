cmake_minimum_required(VERSION 3.21)

project(PortaGallery VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Quick QuickControls2 Sql Concurrent Gui Multimedia)

qt_standard_project_setup()

qt_add_executable(portagallery
    src/main.cpp
    src/photo.h
    src/appconfig.h
    src/appconfig.cpp
    src/database.h
    src/database.cpp
    src/scanner.h
    src/scanner.cpp
    src/thumbnailprovider.h
    src/thumbnailprovider.cpp
    src/gallerycontroller.h
    src/gallerycontroller.cpp
    resources.qrc
)

target_link_libraries(portagallery PRIVATE
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Sql
    Qt6::Concurrent
    Qt6::Gui
    Qt6::Multimedia
)

install(TARGETS portagallery
    BUNDLE DESTINATION .
    RUNTIME DESTINATION bin
)
