QT += core gui svg network widgets websockets

CONFIG += c++17

# FUP UI kit (app/ui): its headers include each other by bare name.
INCLUDEPATH += $$PWD/ui

SOURCES += \
    wifi_pairing.cpp \
    companion_apk.cpp \
    adb_wifi_connector.cpp \
    adb_wifi_dialog.cpp \
    qrcodegen.cpp \
    ui/fup_accessible.cpp \
    ui/fup_badge.cpp \
    ui/fup_button.cpp \
    ui/fup_card.cpp \
    ui/fup_clock.cpp \
    ui/fup_control.cpp \
    ui/fup_field.cpp \
    ui/fup_icon.cpp \
    ui/fup_label.cpp \
    ui/fup_list_row.cpp \
    ui/fup_progress_bar.cpp \
    ui/fup_progress_ring.cpp \
    ui/fup_section_header.cpp \
    ui/fup_segmented.cpp \
    ui/fup_shadow.cpp \
    ui/fup_theme.cpp \
    ui/fup_toggle.cpp \
    ui/spring_animation.cpp \
    device_settings_panel.cpp \
    device_profiles.cpp \
    device_center.cpp \
    device_card_widget.cpp \
    launchpad_model.cpp \
    launchpad_settings.cpp \
    launchpad_window.cpp \
    mac_material.cpp \
    launchpad_settings_dialog.cpp \
    AppAdder.cpp \
    brand_catalog.cpp \
    brand_logos.cpp \
    call_permission_dialog.cpp \
    call_popup.cpp \
    device_status_widget.cpp \
    elided_text_label.cpp \
    linux_theme.cpp \
    platform_style.cpp \
    windows_effects.cpp \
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
    notification_skin.cpp \
    startup_splash.cpp \
    package_share.cpp \
    app_settings_dialog.cpp \
    preferences_tabs.cpp \
    native_dialogs.cpp \
    modal_guard.cpp \
    apk_installer.cpp \
    device_maintenance.cpp \
    install_progress_dialog.cpp \
    phone_app_actions.cpp \
    file_integration.cpp \
    device_picker.cpp \
    notificationhelper.cpp \
    otp_detector.cpp \
    otp_rules_updater.cpp \
    pairing_auth.cpp \
    onboarding_dialog.cpp \
    server.cpp \
    tools_manager.cpp \
    virtual_display_watcher.cpp \
    ws_command_server.cpp

HEADERS += \
    wifi_pairing.h \
    companion_apk.h \
    adb_wifi_connector.h \
    adb_wifi_dialog.h \
    qrcodegen.hpp \
    ui/fup_badge.h \
    ui/fup_button.h \
    ui/fup_card.h \
    ui/fup_clock.h \
    ui/fup_control.h \
    ui/fup_field.h \
    ui/fup_icon.h \
    ui/fup_label.h \
    ui/fup_list_row.h \
    ui/fup_native.h \
    ui/fup_progress_bar.h \
    ui/fup_progress_ring.h \
    ui/fup_section_header.h \
    ui/fup_segmented.h \
    ui/fup_shadow.h \
    ui/fup_sidebar_row.h \
    ui/fup_theme.h \
    ui/fup_toggle.h \
    ui/spring_animation.h \
    device_settings_panel.h \
    device_profiles.h \
    device_center.h \
    device_card_widget.h \
    launchpad_model.h \
    launchpad_settings.h \
    launchpad_window.h \
    mac_effects.h \
    mac_material.h \
    launchpad_settings_dialog.h \
    AppAdder.h \
    brand_catalog.h \
    brand_logos.h \
    mac_notifications.h \
    notification_skin.h \
    startup_splash.h \
    package_share.h \
    app_settings_dialog.h \
    preferences_tabs.h \
    native_dialogs.h \
    modal_guard.h \
    apk_installer.h \
    device_maintenance.h \
    install_progress_dialog.h \
    phone_app_actions.h \
    file_integration.h \
    device_picker.h \
    mac_notifier_apps.h \
    mac_icns.h \
    call_permission_dialog.h \
    call_popup.h \
    device_status_widget.h \
    elided_text_label.h \
    linux_theme.h \
    platform_style.h \
    windows_effects.h \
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
    otp_detector.h \
    otp_rules_updater.h \
    pairing_auth.h \
    onboarding_dialog.h \
    server.h \
    tools_manager.h \
    virtual_display_watcher.h \
    ws_command_server.h

FORMS += \
    mainwindow.ui

TRANSLATIONS += \
    fup_en_US.ts \
    fup_es.ts

CONFIG += lrelease
CONFIG += embed_translations

macx: SOURCES += native_launcher_writer_mac.cpp mac_icns.cpp mac_notifier_apps.cpp
linux:!android: SOURCES += native_launcher_writer_linux.cpp
win32 {
    RC_ICONS = imgs/icon.ico
    SOURCES += native_launcher_writer_win.cpp
    LIBS += -lshell32 -lole32 -luuid -ladvapi32
}

# macOS bundle: registers the fup:// scheme used by the native launchers.
VERSION = 1.1.0

macx {
    # Bundle icon (Finder, Dock, Launchpad). The window icon is set in main.cpp from the resources.
    ICON = $$PWD/../imgs/icon_mac.icns
    QMAKE_INFO_PLIST = info_mac.plist
    # qmake builds the bundle id as prefix + target: org.santech.FUP
    QMAKE_TARGET_BUNDLE_PREFIX = org.santech
    OBJECTIVE_SOURCES += mac_effects.mm mac_notifications.mm
    LIBS += -framework AppKit -framework UserNotifications -framework CoreServices

    # Notifier helper (mac_notifier/fup_notifier.m): a tiny separate executable (no Qt) that FUP
    # copies into one bundle per phone app, so each banner wears that app's icon. It ships in
    # Contents/Resources/fup_notifier.
    notifier.target = fup_notifier
    notifier.depends = $$PWD/mac_notifier/fup_notifier.m
    notifier.commands = clang -fobjc-arc -mmacosx-version-min=11.0 -O2 $$PWD/mac_notifier/fup_notifier.m \
        -framework Cocoa -framework UserNotifications -o $$OUT_PWD/fup_notifier
    QMAKE_EXTRA_TARGETS += notifier
    PRE_TARGETDEPS += fup_notifier
    notifier_bundle.files = fup_notifier
    notifier_bundle.path = Contents/Resources
    QMAKE_BUNDLE_DATA += notifier_bundle

    # Document icons of the two file types FUP installs (.apk, .aab); see tools/make_file_icons.swift.
    file_icons.files = $$PWD/imgs/file_types/fup_apk.icns $$PWD/imgs/file_types/fup_aab.icns
    file_icons.path = Contents/Resources
    QMAKE_BUNDLE_DATA += file_icons
}

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target



include (QSingleApp/singleapplication.pri)
include (QAutostart/QAutostart.pri)


RESOURCES += \
    imgs.qrc \
    otp.qrc \
    ui/ui_kit.qrc
