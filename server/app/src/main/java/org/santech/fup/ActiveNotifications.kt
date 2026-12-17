package org.santech.fup

import android.service.notification.StatusBarNotification

/** Access to the live [NotificationService]; it is only bound while the user keeps notification access on. */
object ActiveNotifications {
    @Volatile
    var service: NotificationService? = null

    fun find(key: String): StatusBarNotification? =
        service?.getActiveNotifications(arrayOf(key))?.firstOrNull { it.key == key }

    fun cancel(key: String) {
        service?.cancelNotification(key)
    }
}
