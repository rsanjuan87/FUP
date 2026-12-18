package org.santech.fup

import android.content.Context
import android.content.SharedPreferences
import android.provider.Settings
import java.util.UUID

/**
 * Where the desktop is reached. Default: `localhost` through `adb reverse`. After a Wi-Fi
 * pairing: the desktop's address on the local network. Nothing here is secret (the token
 * lives in [Pairing]).
 */
object Transport {
    private const val PREFS = "fup_transport"
    private const val KEY_HOST = "host"
    private const val KEY_PORT = "port"
    private const val KEY_WS = "wsPort"
    private const val KEY_NAME = "desktopName"
    private const val KEY_WIFI_ID = "wifiId"
    private val HOST_FORMAT = Regex("^[A-Za-z0-9]([A-Za-z0-9.-]{0,61}[A-Za-z0-9])?$")
    private val IPV4 = Regex("^[0-9]{1,3}(\\.[0-9]{1,3}){3}$")

    private var prefs: SharedPreferences? = null

    @Volatile
    private var host: String? = null
    @Volatile
    private var port = 44333
    @Volatile
    private var wsPort = Defs.DEFAULT_WS_PORT
    @Volatile
    private var name: String? = null

    @Synchronized
    fun init(context: Context) {
        if (prefs != null) return
        val p = context.applicationContext.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        prefs = p
        host = p.getString(KEY_HOST, null)?.takeIf { isValidHost(it) }
        port = p.getInt(KEY_PORT, 44333)
        wsPort = p.getInt(KEY_WS, Defs.DEFAULT_WS_PORT)
        name = p.getString(KEY_NAME, null)
    }

    /** An IPv4 address or a network name such as `MacBook-Air-de-San.local`. */
    fun isValidHost(value: String): Boolean =
        HOST_FORMAT.matches(value) &&
            (!IPV4.matches(value) || value.split('.').all { it.toInt() in 0..255 })

    /** The address that shares the first three octets with one of this phone's IPv4 addresses. */
    fun pickOnLocalSubnet(hosts: List<String>): String {
        val mine = try {
            java.net.NetworkInterface.getNetworkInterfaces().toList().flatMap { it.inetAddresses.toList() }
                .filterIsInstance<java.net.Inet4Address>().mapNotNull { it.hostAddress }
        } catch (e: Exception) {
            emptyList()
        }
        return hosts.firstOrNull { h ->
            IPV4.matches(h) && mine.any { it.substringBeforeLast('.') == h.substringBeforeLast('.') }
        } ?: hosts.first()
    }

    /** True when paired over Wi-Fi: requests go to [host] instead of localhost. */
    val isWifi: Boolean get() = host != null

    fun host(): String = host ?: "127.0.0.1"
    fun port(): Int = if (host != null) port else 44333
    fun wsPort(default: Int): Int = if (host != null) wsPort else default
    fun desktopName(): String? = name

    @Synchronized
    fun setWifi(address: String, httpPort: Int, ws: Int, desktopName: String?) {
        host = address
        port = httpPort
        wsPort = ws
        name = desktopName
        prefs?.edit()?.putString(KEY_HOST, address)?.putInt(KEY_PORT, httpPort)
            ?.putInt(KEY_WS, ws)?.putString(KEY_NAME, desktopName)?.apply()
    }

    /** Only the address changed (the router gave the computer a new IP). */
    @Synchronized
    fun updateAddress(address: String, httpPort: Int, ws: Int) {
        setWifi(address, httpPort, ws, name)
    }

    @Synchronized
    fun clear() {
        host = null
        name = null
        prefs?.edit()?.remove(KEY_HOST)?.remove(KEY_NAME)?.apply()
    }

    /** Stable id of this phone for the Wi-Fi flow: `wifi-` plus 16 letters or digits. */
    @Synchronized
    fun wifiDeviceId(context: Context): String {
        val p = prefs ?: return "wifi-0000000000000000"
        p.getString(KEY_WIFI_ID, null)?.let { return it }
        val androidId = Settings.Secure.getString(context.contentResolver, Settings.Secure.ANDROID_ID)
            ?.filter { it.isLetterOrDigit() }?.take(32)
        val raw = if (androidId != null && androidId.length >= 8) androidId
        else UUID.randomUUID().toString().replace("-", "").take(16)
        val id = "wifi-$raw"
        p.edit().putString(KEY_WIFI_ID, id).apply()
        return id
    }
}
