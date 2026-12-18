package org.santech.fup

/** Action keys sent by the desktop (`--es action ...`). Keep in sync with app/Defs.cpp. */
object Defs {
    const val KEY_GET_PACKAGE_INFO = "fup:packages_info"
    const val KEY_GET_LAUNCHERS = "fup:get_launchers"
    const val KEY_START_SERVICE = "fup:start_service"
    const val KEY_STOP_SERVICE = "fup:stop_service"
    const val KEY_LAUCH_ACTIVITY = "fup:launch_activity"
    const val KEY_GET_NOTIFICATIONS_STATUS = "fup:get_notifications_status"
    const val KEY_GET_REQUEST_NOTIFICATIONS_ACCESS = "fup:request_notifications_access"

    /** Contract v2 bootstrap actions (docs/api-contract.md, "ADB broadcast"). */
    const val KEY_PAIR = "pair"
    const val KEY_UNPAIR = "unpair"
    const val KEY_CONNECT = "connect"
    /** Sent by the desktop over adb: where the computer is on the local network. */
    const val KEY_WIFI = "wifi"

    const val CONTRACT_VERSION = 2
    const val DEFAULT_WS_PORT = 44334
}
