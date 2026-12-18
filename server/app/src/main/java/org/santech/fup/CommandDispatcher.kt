package org.santech.fup

import android.content.Context
import org.json.JSONObject

/** Outcome of a desktop command, sent back as `result{id, ok, error, detail}`. */
data class CommandResult(val ok: Boolean, val error: String? = null, val detail: String? = null) {
    companion object {
        fun ok() = CommandResult(true)
        fun fail(error: String, detail: String? = null) = CommandResult(false, error, detail)
    }
}

/** Routes WebSocket command types to their handlers. */
object CommandDispatcher {
    private const val MAX_REPLY = 4096

    /** Null when [type] is not a command this app knows. */
    fun handle(context: Context, type: String, msg: JSONObject): CommandResult? = try {
        when (type) {
            "notification_action" -> notificationAction(context, msg)
            "dismiss" -> dismiss(msg)
            "call_answer" -> CallControl.answer(context, msg.optString("callId"))
            "call_reject" -> CallControl.reject(context, msg.optString("callId"))
            "call_hangup" -> CallControl.hangup(context, msg.optString("callId"))
            else -> null
        }
    } catch (e: SecurityException) {
        CommandResult.fail("permission_denied")
    } catch (e: Exception) {
        CommandResult.fail("send_failed", e.javaClass.simpleName)
    }

    private fun notificationAction(context: Context, msg: JSONObject): CommandResult {
        val key = msg.optString("key")
        val index = msg.optInt("index", -1)
        val reply = if (msg.has("reply") && !msg.isNull("reply")) msg.optString("reply") else null
        if (key.isEmpty() || index < 0 || (reply != null && reply.length > MAX_REPLY)) {
            return CommandResult.fail("bad_request")
        }
        val sbn = ActiveNotifications.find(key) ?: return CommandResult.fail("not_found", "notification no longer active")
        if (msg.has("postTime") && msg.optLong("postTime") != sbn.postTime) return CommandResult.fail("stale")
        return NotificationActions.fire(context, sbn.notification, index, reply)
    }

    private fun dismiss(msg: JSONObject): CommandResult {
        val key = msg.optString("key")
        if (key.isEmpty()) return CommandResult.fail("bad_request")
        val sbn = ActiveNotifications.find(key) ?: return CommandResult.fail("not_found", "notification no longer active")
        if (sbn.isOngoing || !sbn.isClearable) return CommandResult.fail("not_dismissable")
        ActiveNotifications.cancel(key)
        return CommandResult.ok()
    }
}
