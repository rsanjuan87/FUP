package org.santech.fup

import android.content.Context
import android.util.Log
import okhttp3.ConnectionSpec
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.Response
import okhttp3.WebSocket
import okhttp3.WebSocketListener
import org.json.JSONObject
import java.util.concurrent.Executors
import java.util.concurrent.ScheduledFuture
import java.util.concurrent.TimeUnit

/**
 * WebSocket to the desktop (contract v2). The token travels in the first `hello` message,
 * never in the URL or headers. Nothing is queued while the socket is down.
 */
object CommandSocket {
    private const val TAG = "commandsocket"
    private const val CLOSE_NORMAL = 1000
    private const val CLOSE_UNAUTHORIZED = 4401
    private const val CLOSE_UNKNOWN_DEVICE = 4404
    private val RECONNECT_SECONDS = longArrayOf(1, 2, 5, 10, 30)

    /** No Retrofit interceptor here: the token must not appear in the upgrade request. */
    private val client = OkHttpClient.Builder()
        .connectionSpecs(listOf(ConnectionSpec.CLEARTEXT))
        .pingInterval(20, TimeUnit.SECONDS)
        .build()

    /** Commands run here, not on the OkHttp reader thread. */
    private val commandWorker = Executors.newSingleThreadExecutor()

    private var appContext: Context? = null
    private var port = Defs.DEFAULT_WS_PORT
    private var wanted = false
    private var attempt = 0
    private var reconnect: ScheduledFuture<*>? = null

    @Volatile
    private var socket: WebSocket? = null

    @Volatile
    private var authenticated = false

    /** Starts the connection when it is not already running. */
    @Synchronized
    fun start(context: Context, wsPort: Int) {
        appContext = context.applicationContext
        port = wsPort
        wanted = true
        if (socket == null) connect()
    }

    @Synchronized
    fun stop() {
        wanted = false
        attempt = 0
        reconnect?.cancel(false)
        reconnect = null
        authenticated = false
        socket?.close(CLOSE_NORMAL, "stop")
        socket = null
    }

    /** Sends a JSON event. Returns false (and drops it) when the desktop is not connected. */
    fun send(message: JSONObject): Boolean {
        val ws = socket
        return authenticated && ws != null && ws.send(message.toString())
    }

    private fun connect() {
        reconnect = null
        if (!wanted || Pairing.state != PairState.PAIRED) return
        val request = Request.Builder().url("ws://${Transport.host()}:${Transport.wsPort(port)}/v2/ws").build()
        socket = client.newWebSocket(request, Listener())
    }

    private fun scheduleReconnect() {
        if (!wanted) return
        val delay = Backoff.step(RECONNECT_SECONDS, attempt++)
        reconnect = Backoff.scheduler.schedule({ synchronized(this) { if (socket == null) connect() } }, delay, TimeUnit.SECONDS)
    }

    @Synchronized
    private fun dropped(ws: WebSocket, code: Int) {
        if (ws !== socket) return
        socket = null
        authenticated = false
        if (code == CLOSE_UNAUTHORIZED || code == CLOSE_UNKNOWN_DEVICE) {
            // The token is no longer accepted: stop the loop and ask /hello once, through the backoff.
            wanted = false
            reconnect?.cancel(false)
            reconnect = null
            appContext?.let { Handshake.retryAfterRejection(it) }
        } else {
            scheduleReconnect()
        }
    }

    private class Listener : WebSocketListener() {
        override fun onOpen(webSocket: WebSocket, response: Response) {
            val token = Pairing.token()
            val deviceId = FeedBack.deviceId
            if (token == null || deviceId.isNullOrEmpty()) {
                webSocket.close(CLOSE_NORMAL, "not paired")
                return
            }
            webSocket.send(
                JSONObject().put("v", 2).put("type", "hello").put("deviceId", deviceId)
                    .put("token", token).put("contract", Defs.CONTRACT_VERSION).toString()
            )
        }

        override fun onMessage(webSocket: WebSocket, text: String) {
            if (webSocket !== socket) return
            val msg = try {
                JSONObject(text)
            } catch (e: Exception) {
                return
            }
            when (val type = msg.optString("type")) {
                "hello_ack" -> onAck(webSocket, msg)
                else -> if (authenticated) commandWorker.execute { runCommand(webSocket, type, msg) }
            }
        }

        override fun onClosing(webSocket: WebSocket, code: Int, reason: String) {
            webSocket.close(CLOSE_NORMAL, null)
        }

        override fun onClosed(webSocket: WebSocket, code: Int, reason: String) = dropped(webSocket, code)

        override fun onFailure(webSocket: WebSocket, t: Throwable, response: Response?) {
            Log.d(TAG, "socket failed: ${t.javaClass.simpleName}")
            dropped(webSocket, 0)
        }
    }

    private fun onAck(ws: WebSocket, msg: JSONObject) {
        if (!msg.optBoolean("ok", false)) {
            ws.close(CLOSE_NORMAL, "rejected")
            return
        }
        synchronized(this) {
            if (ws !== socket) return
            authenticated = true
            attempt = 0
        }
        Handshake.resetBackoff()
        appContext?.let { CallMonitor.refresh(it) }
        CallMonitor.current()?.let { send(it.toJson()) }
    }

    private fun runCommand(ws: WebSocket, type: String, msg: JSONObject) {
        // Unknown types are answered "unsupported" when they carry an id, otherwise ignored.
        val answer = appContext?.let { CommandDispatcher.handle(it, type, msg) } ?: CommandResult.fail("unsupported")
        val id = msg.optString("id")
        if (id.isEmpty() || ws !== socket) return
        val json = JSONObject().put("v", 2).put("type", "result").put("id", id).put("ok", answer.ok)
        answer.error?.let { json.put("error", it) }
        answer.detail?.let { json.put("detail", it) }
        ws.send(json.toString())
    }
}
