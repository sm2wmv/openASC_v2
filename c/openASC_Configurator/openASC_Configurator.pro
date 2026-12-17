TEMPLATE = app
TARGET = openASC_Configurator
QT += core gui widgets network serialport
CONFIG += c++17
DESTDIR = bin
OBJECTS_DIR = build
MOC_DIR = build
UI_DIR = build
FORMS = ui/mainwindow.ui ui/submenu.ui
HEADERS = src/mainwindowimpl.h \
    src/generic.h \
    src/bandclass.h \
    src/sequencerclass.h \
    src/radiointerfaceclass.h \
    src/commclass.h \
    src/rxantennaclass.h \
    src/submenuimpl.h \
    src/external_input.h \
    src/settings.h \
    src/rotatorclass.h \
    src/configdocument.h \
    src/readback.h
SOURCES = src/main.cpp \
    src/mainwindowimpl.cpp \
    src/generic.cpp \
    src/bandclass.cpp \
    src/sequencerclass.cpp \
    src/radiointerfaceclass.cpp \
    src/commclass.cpp \
    src/rxantennaclass.cpp \
    src/submenuimpl.cpp \
    src/external_input.cpp \
    src/settings.cpp \
    src/rotatorclass.cpp \
    src/configdocument.cpp \
    src/readback.cpp

HEADERS += src/serialports.h
SOURCES += src/serialports.cpp
HEADERS += src/firmwareupdate.h
SOURCES += src/firmwareupdate.cpp
HEADERS += src/busupdate.h src/busprogress.h src/busscan.h
SOURCES += src/busupdate.cpp src/busscan.cpp
HEADERS += src/appearance.h
SOURCES += src/appearance.cpp
RESOURCES += appearance.qrc
