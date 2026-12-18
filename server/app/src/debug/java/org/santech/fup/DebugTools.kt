package org.santech.fup

import android.Manifest
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import android.util.Log
import androidx.core.app.NotificationCompat
import androidx.core.app.NotificationManagerCompat
import androidx.core.app.RemoteInput
import androidx.core.content.ContextCompat
import java.util.concurrent.atomic.AtomicInteger

/** Debug-only QA tools. The release source set has a stub with the same API and none of this. */
object DebugTools {
    const val TAG = "fup_test"
    const val CHANNEL_ID = MainActivity.NOTIFICATION_CHANNEL_ID
    const val NOTIFICATION_TAG = "fup_test_notification"
    const val EXTRA_OP = "op"
    const val EXTRA_ID = "id"
    const val OP_MARK_READ = "mark_read"
    const val OP_REPLY = "reply"
    const val REPLY_KEY = "reply_text"
    private const val ACTION_POST = "debug_post_notification"

    private val nextId = AtomicInteger((System.currentTimeMillis() and 0xFFFFFF).toInt())

    /** Handles extra broadcast actions of the DUMP-protected receiver. Returns true when consumed. */
    fun handleBroadcast(context: Context, action: String?): Boolean {
        if (action != ACTION_POST) return false
        postTestNotification(context)
        return true
    }

    /** Rich notification: high importance, 'Mark read' and inline 'Reply'. A new id per call. */
    fun postTestNotification(context: Context) {
        val appContext = context.applicationContext
        ensureChannel(appContext)
        val id = nextId.incrementAndGet()
        val notification = NotificationCompat.Builder(appContext, CHANNEL_ID)
            .setContentTitle("FUP test message")
            .setContentText("Debug notification with actions #$id")
            .setSmallIcon(R.drawable.ic_stat_fup)
            .setPriority(NotificationCompat.PRIORITY_HIGH)
            .setAutoCancel(true)
            // The tap action (QA of notification_open): opens the app with a marker extra.
            .setContentIntent(
                PendingIntent.getActivity(
                    appContext, id,
                    Intent(appContext, MainActivity::class.java)
                        .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_SINGLE_TOP)
                        .putExtra("fup_test_deeplink", id),
                    PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
                )
            )
            .addAction(markReadAction(appContext, id))
            .addAction(replyAction(appContext, id))
            .build()
        notify(appContext, id, notification)
    }

    /** Called by [TestActionReceiver] after a reply: repost with the reply as history so the spinner stops. */
    fun acknowledgeReply(context: Context, id: Int, replyLength: Int) {
        val notification = NotificationCompat.Builder(context, CHANNEL_ID)
            .setContentTitle("FUP test message")
            .setContentText("Debug notification with actions #$id")
            .setSmallIcon(R.drawable.ic_stat_fup)
            .setOnlyAlertOnce(true)
            .setRemoteInputHistory(arrayOf<CharSequence>("reply sent ($replyLength chars)"))
            .build()
        notify(context, id, notification)
    }

    fun cancel(context: Context, id: Int) {
        NotificationManagerCompat.from(context).cancel(NOTIFICATION_TAG, id)
    }

    private fun notify(context: Context, id: Int, notification: android.app.Notification) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU &&
            ContextCompat.checkSelfPermission(context, Manifest.permission.POST_NOTIFICATIONS)
            != PackageManager.PERMISSION_GRANTED
        ) {
            Log.w(TAG, "POST_NOTIFICATIONS not granted")
            return
        }
        NotificationManagerCompat.from(context).notify(NOTIFICATION_TAG, id, notification)
    }

    private fun ensureChannel(context: Context) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O) return
        val manager = context.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        manager.createNotificationChannel(
            NotificationChannel(CHANNEL_ID, "NOTIFICATION_CHANNEL_NAME", NotificationManager.IMPORTANCE_HIGH)
        )
    }

    private fun actionIntent(context: Context, op: String, id: Int): Intent =
        Intent().setComponent(ComponentName(context, TestActionReceiver::class.java))
            .putExtra(EXTRA_OP, op)
            .putExtra(EXTRA_ID, id)

    private fun markReadAction(context: Context, id: Int): NotificationCompat.Action {
        val pending = PendingIntent.getBroadcast(
            context, id * 2, actionIntent(context, OP_MARK_READ, id),
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
        )
        return NotificationCompat.Action.Builder(0, "Mark read", pending).build()
    }

    private fun replyAction(context: Context, id: Int): NotificationCompat.Action {
        // RemoteInput results are written into the intent: it has to be mutable.
        val flags = PendingIntent.FLAG_UPDATE_CURRENT or
            (if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) PendingIntent.FLAG_MUTABLE else 0)
        val pending = PendingIntent.getBroadcast(
            context, id * 2 + 1, actionIntent(context, OP_REPLY, id), flags
        )
        val input = RemoteInput.Builder(REPLY_KEY).setLabel("Reply").build()
        return NotificationCompat.Action.Builder(0, "Reply", pending)
            .addRemoteInput(input)
            .setAllowGeneratedReplies(false)
            .build()
    }
}
