QT += core gui widgets network

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

TARGET = hcsvdf_client_qt
TEMPLATE = app

CONFIG += c++17

SOURCES += \
    main.cpp \
    MainWindow.cpp \
    WaveformWidget.cpp

HEADERS += \
    MainWindow.h \
    WaveformWidget.h

# 默认输出目录（可按需调整）
DESTDIR = $$PWD/bin

# Windows 下避免和 min/max 宏冲突（如果你后续引入 windows.h 很有用）
win32:DEFINES += NOMINMAX
