package org.santech.fup

import android.service.notification.NotificationListenerService
import android.service.notification.StatusBarNotification
import java.lang.ref.WeakReference

class NotificationService : NotificationListenerService() {

    override fun onCreate() {
        super.onCreate()
        FeedBack.init(applicationContext)
    }

    override fun onListenerConnected() {
        ActiveNotifications.service = this
        // A live listener keeps the process up: open the v2 session and watch calls from here.
        Handshake.request(applicationContext)
    }

    override fun onListenerDisconnected() {
        clearActive()
    }

    override fun onDestroy() {
        clearActive()
        super.onDestroy()
    }

    private fun clearActive() {
        if (ActiveNotifications.service === this) ActiveNotifications.service = null
    }

    override fun onNotificationPosted(sbn: StatusBarNotification) {
        MsgHelper.printNotif(applicationContext, "posted", sbn)
    }

    override fun onNotificationRemoved(sbn: StatusBarNotification) {
        MsgHelper.printNotif(applicationContext, "removed", sbn)
        updater?.updateApp(sbn.packageName, null)
    }

    companion object {
        private var updaterRef: WeakReference<UpdaterInterface>? = null

        /** UI listener, held weakly so a destroyed activity is never kept alive. */
        var updater: UpdaterInterface?
            get() = updaterRef?.get()
            set(value) {
                updaterRef = value?.let { WeakReference(it) }
            }
    }
}
