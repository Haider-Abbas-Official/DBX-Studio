QT       += core gui svg concurrent sql

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++17
win32:RC_ICONS = icons/dbx-studio.ico

# You can make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

SOURCES += \
    main.cpp \
    mainwindow.cpp \
    DatabaseImport.cpp

HEADERS += \
    mainwindow.h \
    DatabaseImport.h

FORMS += \
    mainwindow.ui \
    workspace.ui \
    schema.ui \
    record.ui

RESOURCES += dashboard.qrc

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target

DBX = backend/DBX_Studio_Console
INCLUDEPATH += $$DBX
SOURCES += $$DBX/Database.cpp $$DBX/Storage.cpp $$DBX/Algorithms.cpp $$DBX/DataStructures.cpp $$DBX/Benchmark.cpp
