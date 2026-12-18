package org.santech.fup

import android.content.BroadcastReceiver
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.provider.Settings
import android.service.notification.NotificationListenerService
import org.json.JSONObject
import android.util.Log


class BroadcastReceiver : BroadcastReceiver() {
    private companion object {
        val PACKAGE_NAME = Regex("^[A-Za-z][A-Za-z0-9_]*(\\.[A-Za-z][A-Za-z0-9_]*)+$")
    }

    override fun onReceive(context: Context, intent: Intent) {
        try {
            val action = intent.getStringExtra("action")
            FeedBack.init(context)
            val deviceId = intent.getStringExtra("deviceId")
            if (!deviceId.isNullOrEmpty()) FeedBack.deviceId = deviceId
            when (action) {
                Defs.KEY_START_SERVICE -> {
                    try {
                        NotificationListenerService.requestRebind(
                            ComponentName(context, NotificationService::class.java)
                        )
                    } catch (e: Exception) {
                        e.printStackTrace()
                    }
                }

                Defs.KEY_STOP_SERVICE -> {
                    context.stopService(Intent(context, NotificationService::class.java))
                }

                Defs.KEY_GET_LAUNCHERS -> {
                    // Heavy work (package scan, PNG encoding, HTTP) runs on the FeedBack worker.
                    // goAsync keeps the process alive until it finishes.
                    val pending = goAsync()
                    val appContext = context.applicationContext
                    FeedBack.io.execute {
                        try {
                            MsgHelper.syncLaunchers(appContext)
                        } catch (e: Exception) {
                            Log.w("broadcast", "launchers not sent: ${e.message}")
                        } finally {
                            pending.finish()
                        }
                    }
                }

                Defs.KEY_GET_PACKAGE_INFO -> {
                    val pkg = intent.getStringExtra("package") ?: return
                    val pm = context.packageManager
                    val appInfo = pm.getApplicationInfo(pkg, 0)
                    val appLabel = pm.getApplicationLabel(appInfo).toString()
                    val s = JSONObject()
                        .put("APP_LABEL", appLabel)
                        .put("APP_PKG", pkg)
                        .toString()
                    MsgHelper.print(context, Defs.KEY_GET_PACKAGE_INFO, s)
                }

                Defs.KEY_LAUCH_ACTIVITY -> launchActivity(context, intent)

                Defs.KEY_GET_NOTIFICATIONS_STATUS -> {
                    val status = MsgHelper.isNotificationServiceEnabled(context)
                    val body = JSONObject().put("notifStatus", status.toString()).toString()
                    FeedBack.i.postNotifStatus(body)
                }

                Defs.KEY_PAIR -> pair(context, intent)

                Defs.KEY_WIFI -> wifi(context, intent)

                Defs.KEY_UNPAIR -> {
                    Transport.clear()
                    Pairing.clear()
                    CommandSocket.stop()
                    Handshake.cancel()
                }

                Defs.KEY_CONNECT -> reconnect(context)

                Defs.KEY_GET_REQUEST_NOTIFICATIONS_ACCESS -> {
                    if (!MsgHelper.isNotificationServiceEnabled(context))
                        openNotificationAccessSettings(context)
                    else {
                        FeedBack.i.postNotifStatus(
                            "{ " +
                                    "\"notifStatus\": \"true\"" +
                                    " }"
                        )
                    }
                }

                else -> if (!DebugTools.handleBroadcast(context, action))
                    Log.w("broadcast", "ignored unknown action")
            }

            Log.d("broadcast", action ?: "done")
        } catch (e: Exception) {
            e.printStackTrace()
        }
    }

    /** Stores the token from the desktop and opens the session. The token is never logged. */
    /**
     * The desktop tells (over adb) where it is on the Wi-Fi network, so the link keeps working
     * without the cable. Picks the address on the phone's own subnet, else the first one.
     */
    private fun wifi(context: Context, intent: Intent) {
        val hosts = intent.getStringExtra("h").orEmpty().split(',').filter { Transport.isValidHost(it) }
        val port = intent.getIntExtra("p", 44333).takeIf { it in 1..65535 } ?: return
        val ws = intent.getIntExtra("w", Defs.DEFAULT_WS_PORT).takeIf { it in 1..65535 } ?: return
        val name = intent.getStringExtra("n")?.take(64)
        if (hosts.isEmpty()) return
        val host = Transport.pickOnLocalSubnet(hosts)
        Transport.setWifi(host, port, ws, name, fromAdb = true)
        Handshake.cancel()
        Handshake.request(context, force = true)
    }

    private fun pair(context: Context, intent: Intent) {
        val token = intent.getStringExtra("token")
        if (token == null || !Pairing.isValidToken(token)) {
            Log.w("broadcast", "pair ignored: invalid token")
            return
        }
        Pairing.setToken(token)
        reconnect(context)
    }

    /** Drops the socket and runs /hello again; the socket reopens once the desktop accepts the phone. */
    private fun reconnect(context: Context) {
        CommandSocket.stop()
        CallMonitor.refresh(context)
        val pending = goAsync()
        Handshake.request(context, force = true) { pending.finish() }
    }

    /** Starts a launcher activity of another app, only if package and activity really exist. */
    private fun launchActivity(context: Context, intent: Intent) {
        val pkg = intent.getStringExtra("package")
        if (pkg.isNullOrEmpty() || !PACKAGE_NAME.matches(pkg)) return
        val pm = context.packageManager
        try {
            var acty = intent.getStringExtra("activity")
            val launch = Intent()
            if (acty.isNullOrEmpty() || acty == "null") {
                launch.action = Intent.ACTION_MAIN
                launch.addCategory(Intent.CATEGORY_LAUNCHER)
                acty = pm.getLaunchIntentForPackage(pkg)?.component?.className
            }
            if (acty.isNullOrEmpty()) return
            val component = ComponentName(pkg, acty)
            // Throws NameNotFoundException when the activity is not declared by that package.
            val info = pm.getActivityInfo(component, 0)
            if (!info.exported || !info.enabled) return
            NotificationService.updater?.updateApp(pkg, pm.getApplicationIcon(pkg))
            launch.component = component
            launch.flags = Intent.FLAG_ACTIVITY_NEW_TASK
            context.startActivity(launch)
        } catch (e: PackageManager.NameNotFoundException) {
            Log.w("broadcast", "launch rejected: $pkg/${intent.getStringExtra("activity")}")
        }
    }

    private fun openNotificationAccessSettings(context: Context) {
        // El servicio de escucha de notificaciones no está habilitado, redirigir para habilitar
        val intent = Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS).apply {
            flags = Intent.FLAG_ACTIVITY_NEW_TASK
        }
        context.startActivity(intent)
    }
}
