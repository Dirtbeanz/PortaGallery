cmake_minimum_required(VERSION 3.21)

project(portagallery VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Test)

qt_add_executable(portagallery
    src/main.cpp
    src/mainwindow.h
    src/mainwindow.cpp
    src/apppaths.h
    src/apppaths.cpp
)

target_link_libraries(portagallery PRIVATE Qt6::Widgets)

install(TARGETS portagallery RUNTIME DESTINATION bin)

enable_testing()

qt_add_executable(tst_apppaths
    tests/tst_apppaths.cpp
    src/apppaths.h
    src/apppaths.cpp
)
target_include_directories(tst_apppaths PRIVATE src)
target_link_libraries(tst_apppaths PRIVATE Qt6::Core Qt6::Test)

add_test(NAME tst_apppaths COMMAND tst_apppaths)
