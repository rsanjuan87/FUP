package org.santech.fup


import android.app.Notification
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
         * Queues the notification on the single FeedBack worker so the listener callback
         * returns at once and the icon always reaches the desktop before the notification.
         */
        fun printNotif(context: Context, status: String, sbn: StatusBarNotification) {
            val appContext = context.applicationContext
            FeedBack.init(appContext)
            FeedBack.io.execute {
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
            var text = try {
                notification.tickerText?.toString() ?: ""
            } catch (e: Exception) {
                ""
            }
            if (text.isBlank())
                text = notification.extras.getCharSequence(Notification.EXTRA_TEXT)?.toString() ?: ""
            if (status == "posted" && text.isBlank() && actions.length() == 0) return

            var iconName = safeName(pkg)
            if (status == "posted") {
                var draw = getPkgIcon(context, pkg)
                    ?: context.getDrawable(R.drawable.ic_launcher_foreground)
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
            val channelId = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                notification.channelId ?: ""
            } else {
                ""
            }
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
                .put("actions", actions)
                .toString()
            FeedBack.i.postNotificationBlocking("[$body]")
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
