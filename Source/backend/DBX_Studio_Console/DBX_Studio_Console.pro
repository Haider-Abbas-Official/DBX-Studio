QT -= gui core

CONFIG += console c++17
CONFIG -= app_bundle
TEMPLATE = app

SOURCES += \
    main.cpp \
    Database.cpp \
    Storage.cpp \
    Algorithms.cpp \
    DataStructures.cpp \
    Benchmark.cpp

HEADERS += \
    Database.h \
    Storage.h \
    Algorithms.h \
    DataStructures.h \
    Benchmark.h
