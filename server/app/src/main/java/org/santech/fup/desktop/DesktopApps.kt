package org.santech.fup.desktop

import android.content.Context
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.drawable.BitmapDrawable
import android.graphics.drawable.Drawable
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import java.util.Locale

/** One launcher entry of the phone. [label] comes from the phone and is shown as plain text. */
data class DesktopApp(val pkg: String, val activity: String, val label: String) {
    val key: String get() = "$pkg/$activity"
}

/** Reads the phone's launcher apps and the small pinned list kept in SharedPreferences. */
object DesktopApps {
    private const val PREFS = "fup_desktop"
    private const val KEY_PINNED = "pinned"
    private const val MAX_PINNED = 8

    fun load(context: Context): List<DesktopApp> {
        val pm = context.packageManager
        val intent = Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER)
        return pm.queryIntentActivities(intent, 0)
            .filter { it.activityInfo.packageName != context.packageName }
            .map {
                DesktopApp(
                    it.activityInfo.packageName,
                    it.activityInfo.name,
                    it.loadLabel(pm).toString()
                )
            }
            .sortedBy { it.label.lowercase(Locale.ROOT) }
    }

    fun icon(context: Context, app: DesktopApp, sizePx: Int): ImageBitmap? = try {
        val d: Drawable = context.packageManager.getActivityIcon(
            android.content.ComponentName(app.pkg, app.activity)
        )
        val bmp = if (d is BitmapDrawable && d.bitmap.width >= sizePx) d.bitmap
        else Bitmap.createBitmap(sizePx, sizePx, Bitmap.Config.ARGB_8888).also {
            val c = Canvas(it)
            d.setBounds(0, 0, sizePx, sizePx)
            d.draw(c)
        }
        bmp.asImageBitmap()
    } catch (e: Exception) {
        null
    }

    fun pinned(context: Context): List<String> =
        context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
            .getString(KEY_PINNED, "").orEmpty().split('\n').filter { it.isNotBlank() }

    fun setPinned(context: Context, keys: List<String>) {
        context.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit()
            .putString(KEY_PINNED, keys.distinct().take(MAX_PINNED).joinToString("\n")).apply()
    }
}
