package org.santech.fup

import android.app.Notification
import android.app.PendingIntent
import android.app.RemoteInput
import android.content.Context
import android.content.Intent
import android.os.Bundle
import org.json.JSONArray
import org.json.JSONObject

/** Describes the buttons of a notification and fires them. Index = position in `Notification.actions`. */
object NotificationActions {
    private const val MAX_ACTIONS = 5
    private const val MAX_TITLE = 64

    /** The `actions` array of the v2 payload. Entries without a PendingIntent are skipped, indexes stay stable. */
    fun describe(notification: Notification): JSONArray {
        val out = JSONArray()
        notification.actions?.forEachIndexed { index, action ->
            if (out.length() >= MAX_ACTIONS || action.actionIntent == null) return@forEachIndexed
            out.put(
                JSONObject()
                    .put("index", index)
                    .put("title", action.title?.toString().orEmpty().take(MAX_TITLE))
                    .put("hasReply", freeFormInput(action) != null)
            )
        }
        return out
    }

    /** Fires the action and reports the outcome with the contract `error` codes. */
    fun fire(context: Context, notification: Notification, index: Int, reply: String?): CommandResult {
        val action = notification.actions?.getOrNull(index)
        val pending: PendingIntent = action?.actionIntent ?: return CommandResult.fail("no_action")
        val fill = if (reply == null) null else {
            val input = freeFormInput(action) ?: return CommandResult.fail("no_reply_input")
            Intent().also {
                RemoteInput.addResultsToIntent(
                    arrayOf(input), it, Bundle().apply { putCharSequence(input.resultKey, reply) }
                )
            }
        }
        return try {
            pending.send(context, 0, fill)
            CommandResult.ok()
        } catch (e: PendingIntent.CanceledException) {
            CommandResult.fail("send_failed", "action was cancelled")
        } catch (e: RuntimeException) {
            CommandResult.fail("send_failed", e.javaClass.simpleName)
        }
    }

    private fun freeFormInput(action: Notification.Action): RemoteInput? =
        action.remoteInputs?.firstOrNull { it.allowFreeFormInput }
}
