package org.santech.fup

import android.content.Context
import android.os.Build
import android.util.Log
import okhttp3.MediaType.Companion.toMediaType
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.RequestBody.Companion.toRequestBody
import org.json.JSONObject
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.InetAddress
import java.net.SocketTimeoutException
import java.util.concurrent.TimeUnit

/** A desktop that answered the discovery broadcast. */
data class FoundDesktop(val host: String, val name: String, val port: Int, val wsPort: Int)

sealed class PairResult {
    object Ok : PairResult()
    object BadCode : PairResult()
    object NoWindow : PairResult()
    object Unreachable : PairResult()
    object Failed : PairResult()
}

/** Pairing with a desktop over the local network, no adb involved. */
object WifiPairClient {
    private const val TAG = "wifipair"
    private const val DISCOVERY_PORT = 44335

    private val client = OkHttpClient.Builder()
        .connectTimeout(4, TimeUnit.SECONDS)
        .readTimeout(6, TimeUnit.SECONDS)
        .build()

    /** Broadcasts "FUP?" and collects answers for [listenMs]. Blocking; call off the main thread. */
    fun discover(listenMs: Int = 1500): List<FoundDesktop> {
        val found = LinkedHashMap<String, FoundDesktop>()
        try {
            DatagramSocket().use { socket ->
                socket.broadcast = true
                socket.soTimeout = 300
                val ping = "FUP?".toByteArray()
                socket.send(DatagramPacket(ping, ping.size, InetAddress.getByName("255.255.255.255"), DISCOVERY_PORT))
                val deadline = System.currentTimeMillis() + listenMs
                val buffer = ByteArray(512)
                while (System.currentTimeMillis() < deadline) {
                    val packet = DatagramPacket(buffer, buffer.size)
                    try {
                        socket.receive(packet)
                    } catch (e: SocketTimeoutException) {
                        continue
                    }
                    val address = packet.address.hostAddress ?: continue
                    if (!Transport.isValidHost(address)) continue
                    try {
                        val json = JSONObject(String(packet.data, 0, packet.length))
                        if (json.optInt("fup") != 1) continue
                        found[address] = FoundDesktop(
                            address, json.optString("name").take(64),
                            json.optInt("port", 44333).takeIf { it in 1..65535 } ?: 44333,
                            json.optInt("ws", Defs.DEFAULT_WS_PORT).takeIf { it in 1..65535 } ?: Defs.DEFAULT_WS_PORT
                        )
                    } catch (e: Exception) {
                        // not ours
                    }
                }
            }
        } catch (e: Exception) {
            Log.w(TAG, "discovery failed: ${e.javaClass.simpleName}")
        }
        return found.values.toList()
    }

    /** Blocking. On success the token, address and device id are stored and a hello is queued. */
    fun pair(context: Context, host: String, port: Int, code: String): PairResult {
        if (!Transport.isValidHost(host) || !Regex("^[0-9]{6}$").matches(code)) return PairResult.Failed
        val app = context.applicationContext
        FeedBack.init(app)
        // Already a device on the desktop through adb: say so, so the Wi-Fi link joins it.
        val known = FeedBack.deviceId?.takeIf { !it.startsWith("wifi-") }
        val body = JSONObject()
            .put("code", code)
            .put("deviceId", Transport.wifiDeviceId(app))
            .put("knownId", known ?: "")
            .put("name", (Build.MODEL ?: "Android").take(64))
            .put("maker", (Build.MANUFACTURER ?: "").take(64))
            .toString()
        val request = Request.Builder()
            .url("http://$host:$port/wifi/pair")
            .post(body.toRequestBody("application/json".toMediaType()))
            .build()
        return try {
            client.newCall(request).execute().use { response ->
                when (response.code) {
                    200 -> {
                        val json = JSONObject(response.body?.string().orEmpty())
                        val token = json.optString("token")
                        if (!Pairing.isValidToken(token)) return PairResult.Failed
                        val ws = json.optInt("wsPort", Defs.DEFAULT_WS_PORT)
                            .takeIf { it in 1..65535 } ?: Defs.DEFAULT_WS_PORT
                        FeedBack.init(app)
                        CommandSocket.stop()
                        Transport.setWifi(host, port, ws, json.optString("name").take(64).ifEmpty { null })
                        val paired = json.optString("deviceId")
                        FeedBack.deviceId = if (known != null && paired == known) known else Transport.wifiDeviceId(app)
                        Pairing.setToken(token)
                        Handshake.cancel()
                        Handshake.request(app, force = true)
                        PairResult.Ok
                    }
                    401 -> PairResult.BadCode
                    403 -> PairResult.NoWindow
                    else -> PairResult.Failed
                }
            }
        } catch (e: java.io.IOException) {
            Log.w(TAG, "pair failed: ${e.javaClass.simpleName}")
            PairResult.Unreachable
        } catch (e: Exception) {
            PairResult.Failed
        }
    }

    /** `fup://pair?h=ip1,ip2&p=44333&c=123456` from the desktop's QR. Tries each address. Blocking. */
    fun pairFromQr(context: Context, raw: String): PairResult {
        val uri = try { android.net.Uri.parse(raw) } catch (e: Exception) { return PairResult.Failed }
        if (uri.scheme != "fup" || uri.host != "pair") return PairResult.Failed
        val hosts = uri.getQueryParameter("h").orEmpty().split(',').filter { Transport.isValidHost(it) }.take(6)
        val port = uri.getQueryParameter("p")?.toIntOrNull()?.takeIf { it in 1..65535 } ?: 44333
        val code = uri.getQueryParameter("c").orEmpty()
        var last: PairResult = PairResult.Failed
        for (h in hosts) {
            last = pair(context, h, port, code)
            if (last != PairResult.Unreachable) return last
        }
        return last
    }

    /** Back to the adb transport. */
    fun forget() {
        CommandSocket.stop()
        Handshake.cancel()
        Transport.clear()
        Pairing.clear()
    }

    /**
     * The desktop is not at the saved address any more (new IP from the router): looks for it
     * again and keeps the same pairing. Blocking.
     */
    fun rediscover(): Boolean {
        val saved = Transport.desktopName() ?: return false
        // The network name first (mDNS), then the broadcast.
        if (Transport.isValidHost(saved) && saved != Transport.host()) {
            val resolves = try { InetAddress.getByName(saved) != null } catch (e: Exception) { false }
            if (resolves) {
                Transport.updateAddress(saved, Transport.port(), Transport.wsPort(Defs.DEFAULT_WS_PORT))
                return true
            }
        }
        val match = discover().firstOrNull { it.name == saved } ?: return false
        if (match.host == Transport.host()) return false
        Transport.updateAddress(match.host, match.port, match.wsPort)
        return true
    }
}
