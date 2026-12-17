@file:Suppress("DEPRECATION") // PhoneStateListener is the only call-state API below Android 12

package org.santech.fup

import android.Manifest
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.provider.ContactsContract
import android.telephony.PhoneStateListener
import android.telephony.TelephonyCallback
import android.telephony.TelephonyManager
import android.util.Log
import androidx.annotation.RequiresApi
import androidx.core.content.ContextCompat
import org.json.JSONObject
import java.util.concurrent.Executors

/**
 * Watches the telephony state and publishes `call_state` events over [CommandSocket].
 * Everything is optional: without READ_PHONE_STATE nothing is registered, without
 * READ_CALL_LOG the number stays empty, without READ_CONTACTS the name stays empty.
 */
object CallMonitor {
    private const val TAG = "callmonitor"

    /** Serial worker: telephony callbacks, the number broadcast and contact lookups never overlap. */
    private val worker = Executors.newSingleThreadExecutor()
    private val tracker = CallTracker(resolveName = ::lookupName)

    private var appContext: Context? = null
    private var registered = false
    private var legacyListener: PhoneStateListener? = null
    private var modernCallback: Any? = null

    /** Latest call event, or null when idle. */
    fun current(): CallEvent? = tracker.current()

    fun has(context: Context, permission: String): Boolean =
        ContextCompat.checkSelfPermission(context, permission) == PackageManager.PERMISSION_GRANTED

    /** The `capabilities.calls` object of /hello. */
    fun capabilities(context: Context): JSONObject = JSONObject()
        .put("state", has(context, Manifest.permission.READ_PHONE_STATE))
        .put("number", has(context, Manifest.permission.READ_CALL_LOG))
        .put("contacts", has(context, Manifest.permission.READ_CONTACTS))
        .put("answer", has(context, Manifest.permission.ANSWER_PHONE_CALLS) && Build.VERSION.SDK_INT >= Build.VERSION_CODES.O)

    /** Registers or unregisters the listeners to match the granted permissions. Safe to call often. */
    @Synchronized
    fun refresh(context: Context) {
        val app = context.applicationContext
        appContext = app
        val granted = has(app, Manifest.permission.READ_PHONE_STATE)
        if (granted && !registered) {
            register(app)
            if (registered) {
                val perms = listOf(
                    Manifest.permission.READ_PHONE_STATE, Manifest.permission.READ_CALL_LOG,
                    Manifest.permission.READ_CONTACTS, Manifest.permission.ANSWER_PHONE_CALLS
                ).count { has(app, it) }
                Log.i(TAG, "call monitor registered ($perms permissions)")
            }
        } else if (!granted && registered) {
            unregister(app)
            Log.i(TAG, "call monitor unregistered")
        }
    }

    private fun register(app: Context) {
        val tm = app.getSystemService(Context.TELEPHONY_SERVICE) as? TelephonyManager ?: return
        try {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                val callback = StateCallback()
                tm.registerTelephonyCallback(worker, callback)
                modernCallback = callback
            } else {
                // PhoneStateListener needs a Looper before API 29, so build it on the main thread.
                Handler(Looper.getMainLooper()).post { listenLegacy(tm) }
            }
            ContextCompat.registerReceiver(
                app, numberReceiver, IntentFilter(TelephonyManager.ACTION_PHONE_STATE_CHANGED),
                ContextCompat.RECEIVER_NOT_EXPORTED
            )
            registered = true
        } catch (e: SecurityException) {
            Log.w(TAG, "call state not available: ${e.message}")
        }
    }

    private fun listenLegacy(tm: TelephonyManager) {
        val listener = object : PhoneStateListener() {
            @Suppress("OVERRIDE_DEPRECATION")
            override fun onCallStateChanged(state: Int, phoneNumber: String?) {
                worker.execute { publish(tracker.onState(state, phoneNumber)) }
            }
        }
        legacyListener = listener
        try {
            tm.listen(listener, PhoneStateListener.LISTEN_CALL_STATE)
        } catch (e: SecurityException) {
            Log.w(TAG, "call state not available: ${e.message}")
        }
    }

    private fun unregister(app: Context) {
        val tm = app.getSystemService(Context.TELEPHONY_SERVICE) as? TelephonyManager
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            (modernCallback as? TelephonyCallback)?.let { tm?.unregisterTelephonyCallback(it) }
            modernCallback = null
        } else {
                    legacyListener?.let { tm?.listen(it, PhoneStateListener.LISTEN_NONE) }
            legacyListener = null
        }
        try {
            app.unregisterReceiver(numberReceiver)
        } catch (e: IllegalArgumentException) {
            Log.d(TAG, "receiver was not registered")
        }
        registered = false
        worker.execute { publish(tracker.onState(0, null)) }
    }

    private fun publish(event: CallEvent?) {
        if (event != null) CommandSocket.send(event.toJson())
    }

    /** The state callback has no number on API 31+, so the number comes from the phone-state broadcast. */
    private val numberReceiver = object : BroadcastReceiver() {
            override fun onReceive(context: Context, intent: Intent) {
            if (intent.getStringExtra(TelephonyManager.EXTRA_STATE) != TelephonyManager.EXTRA_STATE_RINGING) return
            val number = intent.getStringExtra(TelephonyManager.EXTRA_INCOMING_NUMBER)
            if (number.isNullOrEmpty()) return
            worker.execute { publish(tracker.onNumber(number)) }
        }
    }

    @RequiresApi(Build.VERSION_CODES.S)
    private class StateCallback : TelephonyCallback(), TelephonyCallback.CallStateListener {
        override fun onCallStateChanged(state: Int) {
            publish(tracker.onState(state, null))
        }
    }

    /** Runs on [worker]. Empty when READ_CONTACTS is missing or the number is unknown. */
    private fun lookupName(number: String): String {
        val app = appContext ?: return ""
        if (!has(app, Manifest.permission.READ_CONTACTS)) return ""
        return try {
            val uri = Uri.withAppendedPath(ContactsContract.PhoneLookup.CONTENT_FILTER_URI, Uri.encode(number))
            app.contentResolver.query(uri, arrayOf(ContactsContract.PhoneLookup.DISPLAY_NAME), null, null, null)
                ?.use { if (it.moveToFirst()) it.getString(0).orEmpty() else "" }
                ?: ""
        } catch (e: Exception) {
            Log.w(TAG, "contact lookup failed: ${e.javaClass.simpleName}")
            ""
        }
    }
}
