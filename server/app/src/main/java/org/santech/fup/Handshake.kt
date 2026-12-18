package org.santech.fup

import android.content.Context
import android.os.Build
import android.util.Log
import org.json.JSONObject
import java.util.concurrent.ScheduledFuture
import java.util.concurrent.TimeUnit

/**
 * `POST /hello` with backoff retry. A v1 desktop answers 404 without the contract header,
 * which [Pairing] turns into LEGACY: no retries, no WebSocket, no error.
 */
object Handshake {
    private const val TAG = "handshake"
    private val RETRY_SECONDS = longArrayOf(5, 10, 20, 40, 60)

    /** Leaf lock for [attempt] and [retry]; never call out while holding it. */
    private val retryLock = Any()
    private var attempt = 0
    private var retry: ScheduledFuture<*>? = null

    /** Minimum gap between automatic hellos (resume, service start); pair/connect and backoff retries skip it. */
    private const val MIN_INTERVAL_MS = 5_000L

    @Volatile
    private var lastHelloAt = 0L

    /** Single in-flight request: triggers arriving while one is queued share it. */
    private val queued = java.util.concurrent.atomic.AtomicBoolean(false)
    private val waiting = ArrayList<() -> Unit>()

    /** Runs /hello now on the scheduler thread; [onDone] fires afterwards (used to finish goAsync). */
    fun request(context: Context, force: Boolean = false, onDone: (() -> Unit)? = null) {
        val app = context.applicationContext
        if (!force && android.os.SystemClock.elapsedRealtime() - lastHelloAt < MIN_INTERVAL_MS) {
            onDone?.invoke()
            return
        }
        // Refresh now so a fresh permission grant counts even if /hello is slow or fails.
        CallMonitor.refresh(app)
        synchronized(waiting) {
            onDone?.let { waiting.add(it) }
            if (!queued.compareAndSet(false, true)) return
        }
        Backoff.scheduler.execute {
            // From here a new trigger queues another run; callbacks collected so far belong to this one.
            val done = synchronized(waiting) { queued.set(false); ArrayList(waiting).also { waiting.clear() } }
            try {
                hello(app)
            } catch (e: Exception) {
                Log.w(TAG, "hello failed: ${e.javaClass.simpleName}")
            } finally {
                done.forEach { it() }
            }
        }
    }

    /** Blocking probe for the FeedBack worker, so the first notification after a cold start is not lost. */
    @Synchronized
    fun ensureProbed(context: Context) {
        if (!Pairing.probed) hello(context.applicationContext)
    }

    /** Makes sure a retry is pending (a 401 on a notification does not go through [hello]). */
    @Synchronized
    fun ensureRetryScheduled(context: Context) {
        if (Pairing.probed && Pairing.token() == null) return
        synchronized(retryLock) {
            if (retry?.isDone == false) return
            scheduleRetryLocked(context.applicationContext)
        }
    }

    /** The socket was refused (close 4401/4404): one fresh hello after the next backoff step. */
    fun retryAfterRejection(context: Context) = scheduleRetry(context.applicationContext)

    /** Only a hello_ack proves the session works, so only then the backoff starts over. */
    fun resetBackoff() = synchronized(retryLock) { attempt = 0 }

    /** Unpair: drop any pending retry and start over; the next hello comes from pair/connect/resume. */
    fun cancel() = synchronized(retryLock) {
        retry?.cancel(false)
        retry = null
        attempt = 0
    }

    @Synchronized
    private fun hello(context: Context) {
        synchronized(retryLock) {
            retry?.cancel(false)
            retry = null
        }
        lastHelloAt = android.os.SystemClock.elapsedRealtime()
        FeedBack.init(context)
        CallMonitor.refresh(context)
        if (FeedBack.deviceId.isNullOrEmpty()) return scheduleRetry(context)
        val reply = FeedBack.i.postHelloBlocking(body(context)) ?: run {
            // Paired over Wi-Fi and the computer did not answer: it may have a new address.
            if (Transport.isWifi) WifiPairClient.rediscover()
            return scheduleRetry(context)
        }
        when (Pairing.state) {
            PairState.PAIRED -> {
                // attempt is not reset here: only a hello_ack on the socket does that.
                CommandSocket.start(context, reply.wsPort)
                CompanionUpdater.onOffer(context, reply.update)
                MsgHelper.resendLaunchersIfDue(context)
                FeedBack.io.execute {
                    MsgHelper.syncLaunchers(context)
                    MsgHelper.syncWallpaper(context)
                }
            }
            PairState.LEGACY -> {
                resetBackoff()
                CommandSocket.stop()
                MsgHelper.resendLaunchersIfDue(context)
                FeedBack.io.execute {
                    MsgHelper.syncLaunchers(context)
                    MsgHelper.syncWallpaper(context)
                }
            }
            // No token: nothing to retry until a pair/connect broadcast; the banner shows.
            else -> if (Pairing.token() != null) scheduleRetry(context)
        }
    }

    /** Replaces any pending retry, so there is at most one hello per backoff step. */
    private fun scheduleRetry(context: Context) = synchronized(retryLock) { scheduleRetryLocked(context) }

    private fun scheduleRetryLocked(context: Context) {
        retry?.cancel(false)
        val delay = Backoff.step(RETRY_SECONDS, attempt++)
        retry = Backoff.scheduler.schedule({ request(context, force = true) }, delay, TimeUnit.SECONDS)
    }

    private fun body(context: Context): String {
        val version = try {
            context.packageManager.getPackageInfo(context.packageName, 0).versionName.orEmpty()
        } catch (e: Exception) {
            ""
        }
        val capabilities = JSONObject()
            .put("notificationAccess", MsgHelper.isNotificationServiceEnabled(context))
            .put("actions", true)
            .put("calls", CallMonitor.capabilities(context))
            .put("websocket", true)
        return JSONObject()
            .put("contract", Defs.CONTRACT_VERSION)
            .put("appVersion", version)
            .put("wifiId", Transport.wifiDeviceId(context))
            .put("versionCode", CompanionUpdater.installedVersionCode(context))
            .put("sdk", Build.VERSION.SDK_INT)
            .put("capabilities", capabilities)
            .toString()
    }
}
