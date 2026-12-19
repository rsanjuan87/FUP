package org.santech.fup

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.os.Handler
import android.os.Looper
import android.service.notification.NotificationListenerService
import android.service.notification.StatusBarNotification
import java.lang.ref.WeakReference

class NotificationService : NotificationListenerService() {

    override fun onCreate() {
        super.onCreate()
        FeedBack.init(applicationContext)
    }

    // Apps installed, updated or removed (by FUP or by anyone else): the desktop's app list is refreshed.
    private val packageReceiver = object : BroadcastReceiver() {
        override fun onReceive(context: Context, intent: Intent) {
            // Updates send removed + added: replacing alone changes nothing the desktop shows.
            if (intent.action == Intent.ACTION_PACKAGE_REMOVED &&
                intent.getBooleanExtra(Intent.EXTRA_REPLACING, false)
            ) return
            if (intent.data?.schemeSpecificPart == context.packageName) return
            scheduleLauncherSync()
        }
    }
    private val handler = Handler(Looper.getMainLooper())
    private var packageReceiverRegistered = false
    private val syncTask = Runnable {
        FeedBack.io.execute {
            try {
                MsgHelper.syncLaunchers(applicationContext)
            } catch (e: Exception) {
                android.util.Log.w("packages", "launchers not sent: ${e.message}")
            }
        }
    }

    /** Several events arrive together (an install fires a few): one resend after a short quiet time. */
    private fun scheduleLauncherSync() {
        handler.removeCallbacks(syncTask)
        handler.postDelayed(syncTask, 2000)
    }

    private fun watchPackages() {
        if (packageReceiverRegistered) return
        val filter = IntentFilter().apply {
            addAction(Intent.ACTION_PACKAGE_ADDED)
            addAction(Intent.ACTION_PACKAGE_REMOVED)
            addDataScheme("package")
        }
        applicationContext.registerReceiver(packageReceiver, filter)
        packageReceiverRegistered = true
    }

    private fun stopWatchingPackages() {
        handler.removeCallbacks(syncTask)
        if (!packageReceiverRegistered) return
        try {
            applicationContext.unregisterReceiver(packageReceiver)
        } catch (_: IllegalArgumentException) {
        }
        packageReceiverRegistered = false
    }

    override fun onListenerConnected() {
        ActiveNotifications.service = this
        watchPackages()
        // A live listener keeps the process up: open the v2 session and watch calls from here.
        Handshake.request(applicationContext)
    }

    override fun onListenerDisconnected() {
        stopWatchingPackages()
        clearActive()
    }

    override fun onDestroy() {
        stopWatchingPackages()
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
