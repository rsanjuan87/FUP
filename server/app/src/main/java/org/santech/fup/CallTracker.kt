package org.santech.fup

import org.json.JSONObject
import java.util.UUID

/** One `call_state` event of the contract. */
data class CallEvent(
    val state: String,
    val direction: String,
    val number: String,
    val displayName: String,
    val callId: String,
    val timestamp: Long
) {
    fun toJson(): JSONObject = JSONObject()
        .put("v", 2)
        .put("type", "call_state")
        .put("state", state)
        .put("direction", direction)
        .put("number", number)
        .put("displayName", displayName)
        .put("callId", callId)
        .put("timestamp", timestamp)
}

/**
 * State machine over the raw telephony states (0 idle, 1 ringing, 2 offhook). It dedupes
 * repeated callbacks, owns the per-session callId and assumes a single active call.
 * Returns the event to publish, or null when nothing changed.
 */
class CallTracker(
    private val resolveName: (String) -> String,
    private val clock: () -> Long = System::currentTimeMillis
) {
    private var state = IDLE
    private var observed = false
    private var callId = ""
    private var direction = "unknown"
    private var number = ""
    private var name = ""

    /** A number heard before the session started (the broadcast can beat the state callback). */
    private var heldNumber = ""

    @Synchronized
    fun onState(raw: Int, incomingNumber: String?): CallEvent? {
        val next = if (raw == RINGING || raw == OFFHOOK) raw else IDLE
        val firstReport = !observed
        observed = true
        val digits = incomingNumber.orEmpty()
        if (next == state) return if (digits.isEmpty()) null else onNumber(digits)
        if (next == IDLE) {
            val ended = event("idle")
            reset()
            return ended
        }
        if (state == OFFHOOK) return null // call waiting: only one session is tracked
        if (state == IDLE) begin(next, firstReport)
        state = next
        if (digits.isNotEmpty()) setNumber(digits)
        return event(if (next == RINGING) "ringing" else "offhook")
    }

    @Synchronized
    fun onNumber(value: String): CallEvent? {
        if (state == IDLE) {
            heldNumber = value
            return null
        }
        if (value == number) return null
        setNumber(value)
        return current()
    }

    /** The event for the call in progress, or null when idle. */
    @Synchronized
    fun current(): CallEvent? = when (state) {
        RINGING -> event("ringing")
        OFFHOOK -> event("offhook")
        else -> null
    }

    private fun begin(next: Int, firstReport: Boolean) {
        callId = UUID.randomUUID().toString().substring(0, 8)
        direction = when {
            next == RINGING -> "incoming"
            firstReport -> "unknown" // the app started in the middle of a call
            else -> "outgoing"
        }
        if (heldNumber.isNotEmpty()) setNumber(heldNumber)
    }

    private fun setNumber(value: String) {
        number = value
        name = resolveName(value)
    }

    private fun reset() {
        state = IDLE
        callId = ""
        direction = "unknown"
        number = ""
        name = ""
        heldNumber = ""
    }

    private fun event(label: String) = CallEvent(label, direction, number, name, callId, clock())

    private companion object {
        const val IDLE = 0
        const val RINGING = 1
        const val OFFHOOK = 2
    }
}
