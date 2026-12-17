package org.santech.fup

import android.app.NotificationChannel
import android.app.NotificationManager
import android.content.Context
import androidx.core.app.NotificationCompat

/** Release stub: same API as the debug source set, no extra behavior and no debug actions. */
object DebugTools {
    @Suppress("UNUSED_PARAMETER")
    fun handleBroadcast(context: Context, action: String?): Boolean = false

    /** The plain test notification (no actions). */
    fun postTestNotification(context: Context) {
        val manager = context.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        val builder = NotificationCompat.Builder(context, MainActivity.NOTIFICATION_CHANNEL_ID)
            .setContentTitle("My Notification")
            .setContentText("Notification Listener Service Example")
            .setTicker("Notification Listener Service Example")
            .setSmallIcon(R.drawable.ic_launcher_foreground)
            .setAutoCancel(true)
        if (android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.O) {
            manager.createNotificationChannel(
                NotificationChannel(
                    MainActivity.NOTIFICATION_CHANNEL_ID,
                    "NOTIFICATION_CHANNEL_NAME",
                    NotificationManager.IMPORTANCE_HIGH
                )
            )
        }
        manager.notify(System.currentTimeMillis().toInt(), builder.build())
    }
}
