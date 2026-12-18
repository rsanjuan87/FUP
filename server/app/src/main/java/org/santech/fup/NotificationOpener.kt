package org.santech.fup

import android.app.ActivityOptions
import android.app.Notification
import android.app.PendingIntent
import android.content.Context
import android.os.Build

/**
 * Opens what a notification opens when it is tapped on the phone (its `contentIntent`: the chat,
 * the order, the deep link), but on a chosen display, so the desktop shows it in the scrcpy window
 * of that app instead of waking the phone screen.
 */
object NotificationOpener {
    /** Fires the content intent on [displayId] (0 = the default display, no option is set). */
    fun open(context: Context, notification: Notification, displayId: Int): CommandResult {
        val pending: PendingIntent = notification.contentIntent ?: return CommandResult.fail("no_content_intent")
        if (displayId < 0) return CommandResult.fail("bad_request")
        if (displayId > 0 && Build.VERSION.SDK_INT < Build.VERSION_CODES.O) {
            return CommandResult.fail("unsupported", "launching on another display needs Android 8")
        }
        val options = ActivityOptions.makeBasic()
        if (displayId > 0) options.launchDisplayId = displayId
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE) {
            // Since Android 14 the sender of a PendingIntent has to allow the background start.
            options.pendingIntentBackgroundActivityStartMode = ActivityOptions.MODE_BACKGROUND_ACTIVITY_START_ALLOWED
        }
        return try {
            pending.send(context, 0, null, null, null, null, options.toBundle())
            CommandResult.ok()
        } catch (e: PendingIntent.CanceledException) {
            CommandResult.fail("send_failed", "content intent was cancelled")
        } catch (e: RuntimeException) {
            CommandResult.fail("send_failed", e.javaClass.simpleName)
        }
    }
}
