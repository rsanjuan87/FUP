package org.santech.fup

import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.pm.PackageInstaller
import android.net.Uri
import android.os.Build
import android.provider.Settings
import androidx.core.app.NotificationCompat
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL
import java.security.MessageDigest
import java.util.concurrent.Executors

/**
 * Installs an APK the desktop shares over the local network (a phone linked to FUP only over Wi-Fi has no adb).
 * The desktop sends `install_package{share, size, sha256, name}`; the phone downloads `/v2/package/<share>` from
 * the desktop straight into a PackageInstaller session, checks the SHA-256 and commits. Android then asks the user
 * to confirm (the "install unknown apps" permission of FUP is needed once). Progress and the outcome go back as
 * `install_state{share, state, error}` events: downloading, confirm, done, failed.
 */
object PackageInstall {
    private const val ACTION_RESULT = "org.santech.fup.INSTALL_RESULT"
    private const val CHANNEL = "fup_install"
    private val io = Executors.newSingleThreadExecutor()
    private val SHARE = Regex("^[0-9a-f]{32}$")
    private val SHA = Regex("^[0-9a-f]{64}$")

    fun handle(context: Context, msg: JSONObject): CommandResult {
        val share = msg.optString("share")
        val sha = msg.optString("sha256")
        val size = msg.optLong("size", -1)
        val name = msg.optString("name").take(120)
        if (!SHARE.matches(share) || !SHA.matches(sha) || size <= 0) return CommandResult.fail("bad_request")
        val app = context.applicationContext
        if (!app.packageManager.canRequestPackageInstalls()) {
            // Once: the user allows FUP to install apps. The notification opens that settings page.
            notify(app, "FUP", app.getString(R.string.install_needs_permission), settingsIntent(app))
            event(share, "failed", "needs_permission")
            return CommandResult.fail("needs_permission")
        }
        io.execute { download(app, share, sha, size, name) }
        return CommandResult.ok()
    }

    private fun download(context: Context, share: String, sha: String, size: Long, name: String) {
        val installer = context.packageManager.packageInstaller
        var sessionId = -1
        try {
            event(share, "downloading", null)
            val params = PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL)
            params.setSize(size)
            sessionId = installer.createSession(params)
            val digest = MessageDigest.getInstance("SHA-256")
            val connection = URL("http://${Transport.host()}:${Transport.port()}/v2/package/$share")
                .openConnection() as HttpURLConnection
            connection.connectTimeout = 10_000
            connection.readTimeout = 30_000
            installer.openSession(sessionId).use { session ->
                if (connection.responseCode != 200) throw IllegalStateException("desktop answered ${connection.responseCode}")
                var copied = 0L
                connection.inputStream.use { input ->
                    session.openWrite("base.apk", 0, size).use { out ->
                        val buffer = ByteArray(256 * 1024)
                        while (true) {
                            val n = input.read(buffer)
                            if (n < 0) break
                            out.write(buffer, 0, n)
                            digest.update(buffer, 0, n)
                            copied += n
                        }
                        session.fsync(out)
                    }
                }
                val got = digest.digest().joinToString("") { "%02x".format(it) }
                if (copied != size || got != sha) {
                    session.abandon()
                    event(share, "failed", "checksum")
                    return
                }
                val result = Intent(context, ResultReceiver::class.java).setAction(ACTION_RESULT).putExtra("share", share).putExtra("name", name)
                val flags = PendingIntent.FLAG_UPDATE_CURRENT or
                    (if (Build.VERSION.SDK_INT >= 31) PendingIntent.FLAG_MUTABLE else 0)
                session.commit(PendingIntent.getBroadcast(context, sessionId, result, flags).intentSender)
            }
        } catch (e: Exception) {
            if (sessionId >= 0) try { installer.abandonSession(sessionId) } catch (_: Exception) {}
            event(share, "failed", e.message?.take(120) ?: e.javaClass.simpleName)
        }
    }

    /** Result of the PackageInstaller session. */
    class ResultReceiver : BroadcastReceiver() {
        override fun onReceive(context: Context, intent: Intent) {
            val share = intent.getStringExtra("share") ?: return
            val name = intent.getStringExtra("name") ?: "app"
            when (val status = intent.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE)) {
                PackageInstaller.STATUS_PENDING_USER_ACTION -> {
                    val confirm = intent.getParcelableExtra<Intent>(Intent.EXTRA_INTENT)
                    event(share, "confirm", null)
                    if (confirm != null) {
                        confirm.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                        if (Settings.canDrawOverlays(context)) {
                            // With "display over other apps" Android lets the app open it from the background.
                            context.startActivity(confirm)
                        } else {
                            // Without it the system refuses: a notification is the only way, and it asks for the permission.
                            notify(context, name, context.getString(R.string.install_tap_to_confirm), confirm)
                            event(share, "needs_overlay", null)
                        }
                    }
                }
                PackageInstaller.STATUS_SUCCESS -> event(share, "done", null)
                else -> event(share, "failed",
                    intent.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE)?.take(120) ?: "status $status")
            }
        }
    }

    private fun settingsIntent(context: Context) = Intent(
        Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, Uri.parse("package:${context.packageName}")
    ).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)

    private fun notify(context: Context, title: String, text: String, target: Intent) {
        val manager = context.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        manager.createNotificationChannel(NotificationChannel(CHANNEL, "FUP install", NotificationManager.IMPORTANCE_HIGH))
        val pending = PendingIntent.getActivity(
            context, 0, target, PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
        )
        manager.notify(
            0x4655,
            NotificationCompat.Builder(context, CHANNEL)
                .setSmallIcon(android.R.drawable.stat_sys_download_done)
                .setContentTitle(title).setContentText(text)
                .setContentIntent(pending).setAutoCancel(true)
                .setPriority(NotificationCompat.PRIORITY_HIGH).build()
        )
    }

    private fun event(share: String, state: String, error: String?) {
        val json = JSONObject().put("v", 2).put("type", "install_state").put("share", share).put("state", state)
        error?.let { json.put("error", it) }
        CommandSocket.send(json)
    }
}
