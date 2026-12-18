QT += core gui widgets
CONFIG += console c++17 testcase
CONFIG -= app_bundle
TEMPLATE = app
TARGET = otp_detector_test
INCLUDEPATH += ..
SOURCES += \
    otp_detector_test.cpp \
    ../Defs.cpp \
    ../notificationhelper.cpp \
    ../otp_detector.cpp
HEADERS += \
    ../Defs.h \
    ../notificationhelper.h \
    ../otp_detector.h
