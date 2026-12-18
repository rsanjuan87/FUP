package org.santech.fup

import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.provider.Settings
import android.util.Log
import androidx.core.content.FileProvider
import androidx.core.content.pm.PackageInfoCompat
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.RequestBody.Companion.toRequestBody
import org.json.JSONObject
import java.io.File
import java.security.MessageDigest
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicBoolean

/** What the desktop offers in its /hello answer when this companion is older than the one it ships. */
data class UpdateOffer(val versionCode: Long, val versionName: String, val size: Long, val sha256: String) {
    companion object {
        fun parse(json: JSONObject?): UpdateOffer? {
            json ?: return null
            val code = json.optLong("versionCode", 0)
            val sha = json.optString("sha256")
            val size = json.optLong("size", 0)
            if (code <= 0 || size <= 0 || size > MAX_BYTES || !SHA.matches(sha)) return null
            return UpdateOffer(code, json.optString("versionName").take(32), size, sha.lowercase())
        }

        private const val MAX_BYTES = 200L * 1024 * 1024
        private val SHA = Regex("^[0-9a-fA-F]{64}$")
    }
}

/**
 * Companion update over FUP Wi-Fi (a phone on adb is updated by the desktop with `adb install -r`).
 * Downloads the APK from the desktop (authenticated) into app-private storage, verifies size,
 * SHA-256, package name and a higher versionCode, then opens [UpdateInstallActivity], which goes
 * to Android's installer. Android still asks the user to confirm. Never downgrades.
 */
object CompanionUpdater {
    private const val TAG = "companion-update"
    const val APK_NAME = "fup-update.apk"
    const val DIR = "updates"

    private val running = AtomicBoolean(false)

    /** A verified update waits for the installer; Android blocks opening it from the background. */
    private val pendingLaunch = AtomicBoolean(false)

    /** Version already offered in this process: a cancelled install is not re-prompted on every hello. */
    @Volatile
    private var attempted = 0L

    private val client = OkHttpClient.Builder()
        .connectTimeout(10, TimeUnit.SECONDS)
        .readTimeout(60, TimeUnit.SECONDS)
        .build()

    /** Called after a successful, paired /hello. Work runs on the FeedBack worker. */
    fun onOffer(context: Context, offer: UpdateOffer?) {
        offer ?: return
        if (!Transport.isWifi) return
        val app = context.applicationContext
        if (offer.versionCode <= installedVersionCode(app) || offer.versionCode == attempted) return
        if (!running.compareAndSet(false, true)) return
        FeedBack.io.execute {
            try {
                val file = apkFile(app)
                if ((verify(app, file, offer) || download(offer, file)) && verify(app, file, offer)) {
                    attempted = offer.versionCode
                    pendingLaunch.set(true)
                    // Opens at once when FUP is on screen; otherwise MainActivity does it on resume.
                    app.startActivity(
                        Intent(app, UpdateInstallActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                    )
                } else {
                    file.delete()
                }
            } catch (e: Exception) {
                Log.w(TAG, "update failed: ${e.javaClass.simpleName}")
            } finally {
                running.set(false)
            }
        }
    }

    /** Called when FUP comes to the front: opens the installer for an update downloaded in the background. */
    fun launchIfPending(activity: Context) {
        if (pendingLaunch.compareAndSet(true, false) && pendingIsUpgrade(activity))
            activity.startActivity(Intent(activity, UpdateInstallActivity::class.java))
    }

    fun clearPending() = pendingLaunch.set(false)

    fun installedVersionCode(context: Context): Long = try {
        PackageInfoCompat.getLongVersionCode(context.packageManager.getPackageInfo(context.packageName, 0))
    } catch (e: Exception) {
        Long.MAX_VALUE
    }

    fun apkFile(context: Context): File = File(File(context.cacheDir, DIR), APK_NAME)

    private fun download(offer: UpdateOffer, target: File): Boolean {
        val token = Pairing.token() ?: return false
        val deviceId = FeedBack.deviceId ?: return false
        target.parentFile?.mkdirs()
        val tmp = File(target.parentFile, "$APK_NAME.part")
        val host = Transport.host().let { if (it.contains(':')) "[$it]" else it }
        val request = Request.Builder()
            .url("http://$host:${Transport.port()}/companion/apk")
            .header("deviceId", deviceId)
            .header("X-FUP-Contract", Defs.CONTRACT_VERSION.toString())
            .header("X-FUP-Token", token)
            .post(ByteArray(0).toRequestBody(null))
            .build()
        return try {
            client.newCall(request).execute().use { response ->
                if (!response.isSuccessful) return false
                val body = response.body ?: return false
                var total = 0L
                tmp.outputStream().use { out ->
                    body.byteStream().use { input ->
                        val buffer = ByteArray(64 * 1024)
                        while (true) {
                            val n = input.read(buffer)
                            if (n < 0) break
                            total += n
                            if (total > offer.size) return false
                            out.write(buffer, 0, n)
                        }
                    }
                }
            }
            target.delete()
            tmp.renameTo(target)
        } catch (e: Exception) {
            Log.w(TAG, "download failed: ${e.javaClass.simpleName}")
            false
        } finally {
            tmp.delete()
        }
    }

    /** Size, SHA-256, package name and a versionCode above the installed one. */
    private fun verify(context: Context, file: File, offer: UpdateOffer): Boolean {
        if (!file.isFile || file.length() != offer.size) return false
        val digest = MessageDigest.getInstance("SHA-256")
        file.inputStream().use { input ->
            val buffer = ByteArray(64 * 1024)
            while (true) {
                val n = input.read(buffer)
                if (n < 0) break
                digest.update(buffer, 0, n)
            }
        }
        if (digest.digest().joinToString("") { "%02x".format(it) } != offer.sha256) return false
        return pendingIsUpgrade(context)
    }

    /** The file on disk is this app and newer than what is installed. */
    fun pendingIsUpgrade(context: Context): Boolean {
        val file = apkFile(context)
        if (!file.isFile) return false
        val archive = context.packageManager.getPackageArchiveInfo(file.absolutePath, 0) ?: return false
        return archive.packageName == context.packageName &&
            PackageInfoCompat.getLongVersionCode(archive) > installedVersionCode(context)
    }

    fun canInstall(context: Context): Boolean =
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            context.packageManager.canRequestPackageInstalls()
        } else {
            @Suppress("DEPRECATION")
            Settings.Secure.getInt(context.contentResolver, Settings.Secure.INSTALL_NON_MARKET_APPS, 0) == 1
        }

    /** Android 8+: FUP's own "install unknown apps" page; Android 7: the global security setting. */
    fun settingsIntent(context: Context): Intent =
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, Uri.parse("package:${context.packageName}"))
        } else {
            Intent(Settings.ACTION_SECURITY_SETTINGS)
        }

    /** The system installer on the verified file, through a read grant on a FileProvider URI. */
    fun installIntent(context: Context): Intent? {
        val file = apkFile(context)
        if (!file.isFile) return null
        val uri = FileProvider.getUriForFile(context, "${context.packageName}.updates", file)
        return Intent(Intent.ACTION_VIEW)
            .setDataAndType(uri, "application/vnd.android.package-archive")
            .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
    }
}
