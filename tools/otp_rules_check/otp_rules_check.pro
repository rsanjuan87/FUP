# Console tool: checks an OTP rules file (schema, regexes, limits) and runs its test cases and
# those of the rules built into this checkout. Build: qmake && make. See docs/ci.md.
QT += core
QT -= gui
CONFIG += console c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = otp_rules_check
SOURCES += main.cpp ../../app/otp_detector.cpp
HEADERS += ../../app/otp_detector.h
# otp_detector.cpp loads the built-in rules from the Qt resource :/otp_rules.json
RESOURCES += otp.qrc
