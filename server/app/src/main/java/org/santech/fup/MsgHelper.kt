package org.santech.fup


import android.app.Notification
import android.app.WallpaperManager
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.content.pm.ApplicationInfo
import android.content.pm.PackageManager
import android.content.pm.ResolveInfo
import android.graphics.Bitmap
import android.graphics.drawable.Drawable
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.provider.Settings
import android.service.notification.StatusBarNotification
import android.util.Log
import androidx.core.graphics.drawable.toBitmap
import org.json.JSONArray
import org.json.JSONObject
import org.santech.fup.NotificationService.Companion.updater
import java.io.ByteArrayOutputStream
import kotlin.math.max


class MsgHelper {
    companion object {
        private val mainHandler = Handler(Looper.getMainLooper())

        /** True when this app is enabled in the system notification-listener list. */
        fun isNotificationServiceEnabled(context: Context): Boolean {
            val flat = Settings.Secure.getString(context.contentResolver, "enabled_notification_listeners")
            if (flat.isNullOrEmpty()) return false
            return flat.split(":").any {
                ComponentName.unflattenFromString(it)?.packageName == context.packageName
            }
        }

        fun print(context: Context, tag: String, text: String) {
            Log.d(context.packageName, "$tag, $text")
        }

        /**
         * Queues the notification on its own worker so the listener callback returns at once, the
         * icon of this notification reaches the desktop before it, and bulk uploads never delay it.
         */
        fun printNotif(context: Context, status: String, sbn: StatusBarNotification) {
            val appContext = context.applicationContext
            FeedBack.init(appContext)
            FeedBack.notifyIo.execute {
                try {
                    postNotif(appContext, status, sbn)
                } catch (e: Exception) {
                    Log.w("msghelper", "notification dropped: ${e.message}")
                }
            }
        }

        private fun postNotif(context: Context, status: String, sbn: StatusBarNotification) {
            Handshake.ensureProbed(context)
            if (!Pairing.canSend()) {
                Handshake.ensureRetryScheduled(context)
                return
            }
            val notification = sbn.notification
            val pkg = sbn.packageName
            // Summaries are never shown by the desktop: do not even upload the icon.
            if (notification.flags and Notification.FLAG_GROUP_SUMMARY != 0) return
            val actions = NotificationActions.describe(notification)
            val tickerText = try {
                notification.tickerText?.toString() ?: ""
            } catch (e: Exception) {
                ""
            }
            var text = tickerText
            if (text.isBlank())
                text = notification.extras.getCharSequence(Notification.EXTRA_TEXT)?.toString() ?: ""
            // Big-text / inbox styles (many SMS and OTP apps) keep the message only in these extras.
            if (text.isBlank())
                text = notification.extras.getCharSequence(Notification.EXTRA_BIG_TEXT)?.toString() ?: ""
            if (text.isBlank())
                text = notification.extras.getCharSequenceArray(Notification.EXTRA_TEXT_LINES)
                    ?.joinToString("\n") { it.toString() } ?: ""
            if (status == "posted" && text.isBlank() && actions.length() == 0) return

            var iconName = safeName(pkg)
            if (status == "posted") {
                var draw = getPkgIcon(context, pkg)
                    ?: context.getDrawable(R.mipmap.ic_launcher)
                publishIcon(iconName, draw)
                try {
                    val resId: Int? = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
                        notification.smallIcon.resId
                    } else {
                        null
                    }
                    if (resId != null && resId != 0) {
                        val pm = context.packageManager
                        val res = pm.getResourcesForApplication(pm.getApplicationInfo(pkg, 0))
                        val small = res.getDrawable(resId, null)
                        if (!small.isBlank()) {
                            draw = small
                            var name = pkg
                            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                                name += ".${notification.channelId}"
                            }
                            name += ".${notification.category ?: ""}.png"
                            iconName = safeName(name)
                            publishIcon(iconName, small)
                        }
                    }
                } catch (e: Exception) {
                    Log.d("msghelper", "no small icon for $pkg: ${e.message}")
                }
                val shown = draw
                if (shown != null) {
                    mainHandler.post {
                        try {
                            updater?.updateApp("Post: $pkg", shown)
                        } catch (e: Exception) {
                            e.printStackTrace()
                        }
                    }
                }
            }

            var title = notification.extras.getString(Notification.EXTRA_TITLE)
            if (title.isNullOrBlank())
                title = getPkgName(context, pkg) ?: pkg
            val notificationExtras = notification.extras
            val otpContext = NotificationOtpContext.build(
                title = title,
                tickerText = tickerText,
                text = notificationExtras.getCharSequence(Notification.EXTRA_TEXT)?.toString(),
                bigText = notificationExtras.getCharSequence(Notification.EXTRA_BIG_TEXT)?.toString(),
                textLines = notificationExtras
                    .getCharSequenceArray(Notification.EXTRA_TEXT_LINES)
                    ?.map { it.toString() }
                    ?: emptyList(),
            )
            val channelId = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                notification.channelId ?: ""
            } else {
                ""
            }
            // The input-method "keyboard layout changed" status is noise on the computer; other
            // notifications without Android sound (including FUP's debug test) still need mirroring.
            val searchableText = "$title $text"
            val silentStatus = searchableText.contains("keyboard layout", ignoreCase = true)
                || searchableText.contains("keyboard layout set", ignoreCase = true)
            // v1 fields first (a v1 desktop reads only those), then the v2 additions.
            val body = JSONObject()
                .put("status", status)
                .put("NID", sbn.id.toString())
                .put("MSG", text)
                .put("PKGID", pkg)
                .put("PKGNAME", title)
                .put("category", notification.category ?: "")
                .put("chanel", channelId)
                .put("icon", iconName)
                .put("end", "end")
                .put("key", sbn.key)
                .put("id", sbn.id)
                .put("tag", sbn.tag ?: "")
                .put("postTime", sbn.postTime)
                .put("isGroupSummary", false)
                .put("groupKey", sbn.groupKey ?: "")
                .put("ongoing", notification.flags and Notification.FLAG_ONGOING_EVENT != 0)
                .put("persistent", notification.flags and Notification.FLAG_NO_CLEAR != 0
                    || notification.flags and Notification.FLAG_ONGOING_EVENT != 0)
                .put("silent", silentStatus)
                .put("actions", actions)
                .put("otpContext", otpContext)
                .toString()
            FeedBack.i.postNotificationBlocking("[$body]")
        }

        @Volatile
        private var lastWallpaperHash = 0

        /**
         * Uploads the phone wallpaper once per session/process while it stays the same: scaled to
         * 800 px on the long side, JPEG quality 80, at most 1 MB. Runs on the FeedBack worker.
         */
        fun syncWallpaper(context: Context) {
            try {
                val drawable = WallpaperManager.getInstance(context).drawable ?: return
                val source = drawableToBitmap(drawable)
                val maxSide = 800
                val longest = max(source.width, source.height)
                val bitmap = if (longest > maxSide) {
                    val scale = maxSide.toFloat() / longest
                    Bitmap.createScaledBitmap(
                        source,
                        max(1, (source.width * scale).toInt()),
                        max(1, (source.height * scale).toInt()),
                        true
                    )
                } else {
                    source
                }
                val out = ByteArrayOutputStream()
                bitmap.compress(Bitmap.CompressFormat.JPEG, 80, out)
                val bytes = out.toByteArray()
                if (bytes.isEmpty() || bytes.size > 1024 * 1024) return
                val hash = bytes.contentHashCode()
                if (hash == lastWallpaperHash) return
                if (FeedBack.i.postWallpaperBlocking(bytes)) lastWallpaperHash = hash
            } catch (e: Exception) {
                Log.w("msghelper", "wallpaper not sent: ${e.message}")
            }
        }

        @Volatile
        private var launchersDue = false

        /**
         * Sends the launcher list first (so the desktop knows the apps), then one icon per app.
         * Call from the FeedBack worker. When the desktop does not accept requests yet the work
         * is remembered and redone after the pairing completes.
         */
        fun syncLaunchers(context: Context) {
            Handshake.ensureProbed(context)
            if (!Pairing.canSend()) {
                launchersDue = true
                Handshake.ensureRetryScheduled(context)
                return
            }
            launchersDue = false
            val pm = context.packageManager
            val arr = JSONArray()
            val icons = LinkedHashMap<String, Drawable>()
            for (i in getLauncherApps(context)) {
                val pkg = i.activityInfo.packageName
                // FUP itself is a synchronization service, not an app the desktop should mirror.
                if (pkg == context.packageName) continue
                val activity = i.activityInfo.targetActivity ?: i.activityInfo.name
                arr.put(
                    JSONObject()
                        .put("LAUNCHER_LABEL", i.loadLabel(pm).toString())
                        .put("LAUNCHER_ACTY", activity)
                        .put("LAUNCHER_PKG", pkg)
                )
                icons.putIfAbsent(pkg, i.loadIcon(pm))
            }
            // The desktop asked again: resend every icon in case its cache was cleared.
            FeedBack.forgetUploadedIcons()
            FeedBack.i.postLaunchersBlocking(arr.toString(), isNotificationServiceEnabled(context))
            for ((pkg, draw) in icons) {
                publishIcon(safeName(pkg), draw)
            }
        }

        /** Redoes a launcher request that was dropped while the phone was not paired. */
        fun resendLaunchersIfDue(context: Context) {
            if (!launchersDue) return
            FeedBack.io.execute {
                try {
                    syncLaunchers(context)
                } catch (e: Exception) {
                    Log.w("msghelper", "launchers not sent: ${e.message}")
                }
            }
        }

        /** File-name safe version of an icon id (the desktop stores icons by this name). */
        fun safeName(name: String): String = name.replace(Regex("[^A-Za-z0-9._-]"), "_")

        /** Encodes and uploads an icon once per session. Call from the FeedBack worker only. */
        fun publishIcon(name: String, draw: Drawable?) {
            if (draw == null || FeedBack.isIconUploaded(name)) return
            try {
                val out = ByteArrayOutputStream()
                drawableToBitmap(draw).compress(Bitmap.CompressFormat.PNG, 100, out)
                FeedBack.i.postIconBlocking(name, out.toByteArray())
            } catch (e: Exception) {
                Log.w("msghelper", "icon $name not sent: ${e.message}")
            }
        }

        private fun getPkgIcon(context: Context, pkgId: String): Drawable? {
            val pm = context.packageManager
            val ai: ApplicationInfo = try {
                pm.getApplicationInfo(pkgId, PackageManager.GET_META_DATA)
            } catch (e: PackageManager.NameNotFoundException) {
                return null
            }
            return pm.getApplicationIcon(ai)
        }

        private fun getPkgName(context: Context, pkgId: String): String? {
            val pm = context.packageManager
            val ai: ApplicationInfo = try {
                pm.getApplicationInfo(pkgId, PackageManager.GET_META_DATA)
            } catch (e: PackageManager.NameNotFoundException) {
                return null
            }
            return pm.getApplicationLabel(ai).toString()
        }

        fun getLauncherApps(context: Context): List<ResolveInfo> {
            val pm = context.packageManager
            val intent = Intent(Intent.ACTION_MAIN, null).apply {
                addCategory(Intent.CATEGORY_LAUNCHER)
            }
            return pm.queryIntentActivities(intent, 0)
        }

        fun drawableToBitmap(pd: Drawable): Bitmap {
            return pd.toBitmap(max(512, pd.intrinsicWidth), max(512, pd.intrinsicHeight), Bitmap.Config.ARGB_8888)
        }

        /** True when every pixel is fully transparent (a small icon that failed to render). */
        private fun Drawable.isBlank(): Boolean {
            val bitmap = toBitmap(64, 64, Bitmap.Config.ARGB_8888)
            for (x in 0 until bitmap.width) {
                for (y in 0 until bitmap.height) {
                    if (bitmap.getPixel(x, y) ushr 24 != 0) return false
                }
            }
            return true
        }
    }
}
