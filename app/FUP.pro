QT += core gui svg network widgets websockets

CONFIG += c++17

SOURCES += \
    AppAdder.cpp \
    call_permission_dialog.cpp \
    call_popup.cpp \
    device_status_widget.cpp \
    elided_text_label.cpp \
    notification_popup.cpp \
    popup_style.cpp \
    popup_style_mac.cpp \
    Defs.cpp \
    Device.cpp \
    WrapLayout.cpp \
    application.cpp \
    config.cpp \
    configdialog.cpp \
    devicesmanager.cpp \
    main.cpp \
    mainwindow.cpp \
    models/launcherinfo.cpp \
    native_launcher_format.cpp \
    native_launcher_writer.cpp \
    notificationhelper.cpp \
    pairing_auth.cpp \
    server.cpp \
    virtual_display_watcher.cpp \
    ws_command_server.cpp

HEADERS += \
    AppAdder.h \
    call_permission_dialog.h \
    call_popup.h \
    device_status_widget.h \
    elided_text_label.h \
    notification_popup.h \
    popup_style.h \
    Defs.h \
    Device.h \
    WrapLayout.h \
    application.h \
    config.h \
    configdialog.h \
    devicesmanager.h \
    mainwindow.h \
    models/launcherinfo.h \
    native_launcher_format.h \
    native_launcher_writer.h \
    notificationhelper.h \
    pairing_auth.h \
    server.h \
    virtual_display_watcher.h \
    ws_command_server.h

FORMS += \
    configdialog.ui \
    mainwindow.ui

TRANSLATIONS += \
    fup_en_US.ts \
    fup_es.ts

CONFIG += lrelease
CONFIG += embed_translations

macx: SOURCES += native_launcher_writer_mac.cpp
linux:!android: SOURCES += native_launcher_writer_linux.cpp
win32 {
    SOURCES += native_launcher_writer_win.cpp
    LIBS += -lshell32 -lole32 -luuid -ladvapi32
}

# macOS bundle: registers the fup:// scheme used by the native launchers.
VERSION = 1.1.0

macx {
    QMAKE_INFO_PLIST = info_mac.plist
    # qmake builds the bundle id as prefix + target: org.santech.FUP
    QMAKE_TARGET_BUNDLE_PREFIX = org.santech
}

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target



include (QSingleApp/singleapplication.pri)
include (QAutostart/QAutostart.pri)


RESOURCES += \
    imgs.qrc
