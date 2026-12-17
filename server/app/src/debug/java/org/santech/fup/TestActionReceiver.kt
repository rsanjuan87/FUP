package org.santech.fup

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.util.Log
import androidx.core.app.RemoteInput

/** Debug only. Receives the actions of the QA test notification; logs no user text, only lengths. */
class TestActionReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        val id = intent.getIntExtra(DebugTools.EXTRA_ID, 0)
        when (intent.getStringExtra(DebugTools.EXTRA_OP)) {
            DebugTools.OP_MARK_READ -> {
                Log.i(DebugTools.TAG, "test action: mark_read")
                DebugTools.cancel(context, id)
            }
            DebugTools.OP_REPLY -> {
                val text = RemoteInput.getResultsFromIntent(intent)
                    ?.getCharSequence(DebugTools.REPLY_KEY)
                Log.i(DebugTools.TAG, "test action: reply len=${text?.length ?: 0}")
                DebugTools.acknowledgeReply(context, id, text?.length ?: 0)
            }
            else -> Log.w(DebugTools.TAG, "test action: unknown")
        }
    }
}
