QT += core gui quick quickcontrols2 testlib
CONFIG += c++17 testcase
TARGET = notebook_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += ../src/backend.h ../src/store.h ../src/theme.h ../src/translator.h
SOURCES += notebook_tests.cpp ../src/backend.cpp ../src/store.cpp ../src/theme.cpp ../src/translator.cpp
RESOURCES += ../src/resources.qrc
