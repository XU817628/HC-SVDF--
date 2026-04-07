cmake_minimum_required(VERSION 3.16)
project(hcsvdf_client_qt LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 兼容 Qt6 / Qt5
find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets Network)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets Network)

set(SRC
    main.cpp
    MainWindow.cpp
    WaveformWidget.cpp
)

set(HDR
    MainWindow.h
    WaveformWidget.h
)

add_executable(hcsvdf_client_qt ${SRC} ${HDR})

target_link_libraries(hcsvdf_client_qt
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Network
)

