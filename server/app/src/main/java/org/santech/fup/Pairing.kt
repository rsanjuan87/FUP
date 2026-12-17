package org.santech.fup

import android.content.Context
import android.content.SharedPreferences

enum class PairState { UNPAIRED, PENDING, PAIRED, LEGACY }

/**
 * Pair token and [PairState]. The token lives in a private preferences file that the
 * backup rules exclude. It is never logged.
 */
object Pairing {
    private const val PREFS = "fup_pairing"
    private const val KEY_TOKEN = "pairToken"
    private const val HELLO_PATH = "/hello"
    private val TOKEN_FORMAT = Regex("^[A-Za-z0-9._-]{16,128}$")

    private var prefs: SharedPreferences? = null

    @Volatile
    private var token: String? = null

    @Volatile
    var state: PairState = PairState.UNPAIRED
        private set

    /** True once a /hello got any answer, so the UI does not flash "not paired" at startup. */
    @Volatile
    var probed: Boolean = false
        private set

    /** UI hook, called on any thread. Set it in onCreate and clear it in onDestroy. */
    @Volatile
    var listener: Runnable? = null

    @Synchronized
    fun init(context: Context) {
        if (prefs != null) return
        val p = context.applicationContext.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        prefs = p
        token = p.getString(KEY_TOKEN, null)?.takeIf { TOKEN_FORMAT.matches(it) }
        state = if (token != null) PairState.PENDING else PairState.UNPAIRED
    }

    fun token(): String? = token

    fun isValidToken(value: String): Boolean = TOKEN_FORMAT.matches(value)

    /** Stores a token already checked with [isValidToken]. */
    fun setToken(value: String) {
        token = value
        prefs?.edit()?.putString(KEY_TOKEN, value)?.apply()
        update(PairState.PENDING)
    }

    fun clear() {
        token = null
        prefs?.edit()?.remove(KEY_TOKEN)?.apply()
        update(PairState.UNPAIRED)
    }

    /** Notifications and launchers are only sent when the desktop accepts them. */
    fun canSend(): Boolean = state == PairState.PAIRED || state == PairState.LEGACY

    /**
     * Called by the HTTP interceptor for every response. Only /hello may decide LEGACY, so a
     * stray error without the header on another route cannot drop a working v2 session.
     */
    fun observe(path: String, code: Int, v2Peer: Boolean, helloPaired: Boolean? = null) {
        val hello = path == HELLO_PATH
        val waiting = if (token != null) PairState.PENDING else PairState.UNPAIRED
        if (hello) markProbed()
        when {
            !v2Peer -> if (hello) update(PairState.LEGACY)
            code == 401 -> update(waiting)
            // 2xx with paired:false means the desktop does not accept our token: same as a 401.
            hello && helloPaired == false -> update(waiting)
            code in 200..299 -> update(if (token != null) PairState.PAIRED else PairState.UNPAIRED)
            hello -> update(waiting)
        }
    }

    private fun markProbed() {
        if (probed) return
        probed = true
        listener?.run()
    }

    private fun update(next: PairState) {
        if (state == next) return
        state = next
        listener?.run()
    }
}
