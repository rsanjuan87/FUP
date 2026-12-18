package org.santech.fup

import android.Manifest
import android.content.Context
import android.os.Build
import android.telecom.TelecomManager

/** Answer, reject and hang up through TelecomManager. Never throws: failures become a [CommandResult]. */
object CallControl {
    @Suppress("DEPRECATION")
    fun answer(context: Context, callId: String): CommandResult {
        checkCall(context, callId, "ringing")?.let { return it }
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O) return CommandResult.fail("unsupported", "needs Android 8")
        return withTelecom(context) { it.acceptRingingCall() }
    }

    fun reject(context: Context, callId: String): CommandResult = end(context, callId, "ringing")

    fun hangup(context: Context, callId: String): CommandResult = end(context, callId, "offhook")

    @Suppress("DEPRECATION")
    private fun end(context: Context, callId: String, expected: String): CommandResult {
        checkCall(context, callId, expected)?.let { return it }
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.P) return CommandResult.fail("unsupported", "needs Android 9")
        return withTelecom(context) { tm ->
            if (!tm.endCall()) throw IllegalStateException("endCall returned false")
        }
    }

    /** Null when the call exists in the expected state and the permission is granted. */
    private fun checkCall(context: Context, callId: String, expected: String): CommandResult? {
        if (callId.isEmpty()) return CommandResult.fail("bad_request")
        val current = CallMonitor.current()
        if (current == null || current.callId != callId) return CommandResult.fail("not_found", "no such call")
        if (current.state != expected) return CommandResult.fail("not_found", "call is ${current.state}")
        if (!CallMonitor.has(context, Manifest.permission.ANSWER_PHONE_CALLS)) return CommandResult.fail("permission_denied")
        return null
    }

    private fun withTelecom(context: Context, block: (TelecomManager) -> Unit): CommandResult {
        val tm = context.getSystemService(Context.TELECOM_SERVICE) as? TelecomManager
            ?: return CommandResult.fail("unsupported", "no telecom service")
        return try {
            block(tm)
            CommandResult.ok()
        } catch (e: SecurityException) {
            CommandResult.fail("permission_denied", e.message?.take(120))
        } catch (e: Exception) {
            CommandResult.fail("send_failed", e.message?.take(120))
        }
    }
}
