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
    private const val KEY_VIA_ADB = "viaAdb"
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

    /**
     * True when the address came from the desktop over adb (the phone is also on a cable or
     * wireless adb): then `localhost` (adb reverse) is used while it answers and the network
     * address only when it does not. False after a pairing over Wi-Fi alone.
     */
    @Volatile
    private var viaAdb = false
    @Volatile
    private var localOk = false
    @Volatile
    private var localCheckedAt = 0L

    @Synchronized
    fun init(context: Context) {
        if (prefs != null) return
        val p = context.applicationContext.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        prefs = p
        host = p.getString(KEY_HOST, null)?.takeIf { isValidHost(it) }
        port = p.getInt(KEY_PORT, 44333)
        wsPort = p.getInt(KEY_WS, Defs.DEFAULT_WS_PORT)
        name = p.getString(KEY_NAME, null)
        viaAdb = p.getBoolean(KEY_VIA_ADB, false)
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

    /** adb reverse answers on localhost (checked at most every few seconds). */
    private fun localReachable(): Boolean {
        val now = android.os.SystemClock.elapsedRealtime()
        if (now - localCheckedAt < 4000) return localOk
        localOk = try {
            java.net.Socket().use { it.connect(java.net.InetSocketAddress("127.0.0.1", 44333), 250); true }
        } catch (e: Exception) {
            false
        }
        localCheckedAt = now
        return localOk
    }

    /** A request over the tunnel failed: the network address is used for a while. */
    fun localFailed() {
        localOk = false
        localCheckedAt = android.os.SystemClock.elapsedRealtime() + 6000
    }

    private fun useLocal(): Boolean = host == null || (viaAdb && localReachable())

    /** True while requests go to `localhost` although a network address is known. */
    fun usingLocal(): Boolean = host != null && useLocal()

    fun host(): String = if (useLocal()) "127.0.0.1" else host!!
    fun port(): Int = if (useLocal()) 44333 else port
    fun wsPort(default: Int): Int = if (useLocal()) default else wsPort
    fun desktopName(): String? = name

    @Synchronized
    fun setWifi(address: String, httpPort: Int, ws: Int, desktopName: String?, fromAdb: Boolean = false) {
        viaAdb = fromAdb
        host = address
        port = httpPort
        wsPort = ws
        name = desktopName
        prefs?.edit()?.putString(KEY_HOST, address)?.putInt(KEY_PORT, httpPort)
            ?.putInt(KEY_WS, ws)?.putString(KEY_NAME, desktopName)?.putBoolean(KEY_VIA_ADB, fromAdb)?.apply()
    }

    /** Only the address changed (the router gave the computer a new IP). */
    @Synchronized
    fun updateAddress(address: String, httpPort: Int, ws: Int) {
        setWifi(address, httpPort, ws, name, viaAdb)
    }

    @Synchronized
    fun clear() {
        host = null
        name = null
        viaAdb = false
        prefs?.edit()?.remove(KEY_HOST)?.remove(KEY_NAME)?.remove(KEY_VIA_ADB)?.apply()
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
