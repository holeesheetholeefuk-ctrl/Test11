TEMPLATE = lib
TARGET = qmltermwidget
QT += qml quick widgets network
CONFIG += qt plugin
DEFINES += QTERMWIDGET_LIBRARY

include(lib.pri)

DESTDIR = $$OUT_PWD/QMLTermWidget

INCLUDEPATH += $$PWD/lib $$PWD/src
DEPENDPATH  += $$PWD/lib

HEADERS += $$PWD/src/qmltermwidget_plugin.h
SOURCES += $$PWD/src/qmltermwidget_plugin.cpp

# Copy the files the plugin needs next to the DLL
QMAKE_POST_LINK = $(COPY_DIR) $$shell_path($$PWD/lib/color-schemes) $$shell_path($$DESTDIR/color-schemes) && \
    $(COPY_DIR) $$shell_path($$PWD/lib/kb-layouts) $$shell_path($$DESTDIR/kb-layouts) && \
    $(COPY_FILE) $$shell_path($$PWD/src/qmldir) $$shell_path($$DESTDIR) && \
    $(COPY_FILE) $$shell_path($$PWD/src/QMLTermScrollbar.qml) $$shell_path($$DESTDIR)

# Parallel compile with MSVC (nmake itself is single-threaded)
win32-msvc*: QMAKE_CXXFLAGS += /MP
