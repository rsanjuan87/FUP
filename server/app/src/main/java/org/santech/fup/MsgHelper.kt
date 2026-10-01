package org.santech.fup


import android.app.Notification
import android.content.Context
import android.content.Intent
import android.content.pm.ApplicationInfo
import android.content.pm.PackageManager
import android.content.pm.ResolveInfo
import android.graphics.Bitmap
import android.graphics.Bitmap.CompressFormat
import android.graphics.Canvas
import android.graphics.drawable.Drawable
import android.graphics.drawable.Icon
import android.graphics.drawable.VectorDrawable
import android.os.Build
import android.service.notification.StatusBarNotification
import android.util.Log
import androidx.compose.ui.graphics.Color
import androidx.core.graphics.drawable.toBitmap
import org.santech.fup.NotificationService.Companion.updater
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.FileOutputStream
import java.util.*
import kotlin.math.max


class MsgHelper {
    companion object {
        fun print(context: Context, tag: String, text: String) {
            Log.d(context.packageName, "$tag, $text")
        }

        fun printNotif(context: Context, tag: String, status: String, sbn: StatusBarNotification) {
            var draw = saveAppIcon(context, sbn.packageName)
            var iconName = sbn.packageName
            try{
                val icon: Int? = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
                    sbn.notification.smallIcon.resId
                } else {
//                sbn.notification.smallIcon.resId
                    null
                }
                val packageManager = context.packageManager
                val applicationInfo = packageManager.getApplicationInfo(sbn.packageName, 0)
                val resources = packageManager.getResourcesForApplication(applicationInfo)
                val d  = resources.getDrawable(icon!!, null)
                if (!d.isBlack()){
                    draw = d
                }
                var name = sbn.packageName
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                    name+=".${sbn.notification.channelId}"
                }
                name+=".${sbn.notification.category}.png"
                saveIcon(context, name, draw)
                iconName = name
            }catch (e: Exception){
                e.printStackTrace()
            }

            try {
                updater!!.updateApp("Post: " + sbn.packageName, draw)
            } catch (e: Exception) {
                e.printStackTrace()
            }
            var text = ""// sbn.notification.extras.getCharSequence(Notification.EXTRA_TEXT).toString()
            try {
                text = sbn.notification.tickerText.toString()
            } catch (e: Exception) {
                e.printStackTrace()
            }
            if (text.isBlank())
                text = sbn.notification.extras.getCharSequence(Notification.EXTRA_TEXT).toString()
            var title = sbn.notification.extras.getString(Notification.EXTRA_TITLE)
            if (title.isNullOrBlank())
                title = getPkgName(context, sbn.packageName)
            val channelId = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                sbn.notification.channelId
            } else {
                ""
            }
            val body = "{" +
                    "\"status\": \"$status\" \t," +
                    "\"NID\": \"${sbn.id}\" \t," +
                    "\"MSG\": \"${text}\" \t," +
                    "\"PKGID\": \"${sbn.packageName}\" \t," +
                    "\"PKGNAME\": \"${title}\" \t," +
                    "\"category\": \"${sbn.notification.category}\" \t," +
                    "\"chanel\": \"${channelId}\" \t," +
                    "\"icon\": \"${iconName}\" \t," +
                    "\"end\": \"end\" \t" +
                    "}";
//            print(context, tag, body)
            FeedBack.i.postNotification("[$body]")
        }

        private fun getPkgIcon(context: Context, pkgId: String): Drawable? {

            val pm = context.packageManager
            val ai: ApplicationInfo? = try {
                pm.getApplicationInfo(pkgId, PackageManager.GET_META_DATA)
            } catch (e: PackageManager.NameNotFoundException) {
                e.printStackTrace()
                return null
            }

            if (ai != null) {
                return pm.getApplicationIcon(ai)
            }
            return null
        }

        private fun getPkgName(context: Context, pkgId: String): String? {

            val pm = context.packageManager
            val ai: ApplicationInfo? = try {
                pm.getApplicationInfo(pkgId, PackageManager.GET_META_DATA)
            } catch (e: PackageManager.NameNotFoundException) {
                e.printStackTrace()
                return null
            }

            if (ai != null) {
                return pm.getApplicationLabel(ai).toString()
            }
            return null
        }

        fun getLauncherApps(context: Context): List<ResolveInfo> {
            val pm = context.packageManager
            val intent = Intent(Intent.ACTION_MAIN, null).apply {
                addCategory(Intent.CATEGORY_LAUNCHER)
            }

            val launchers = pm.queryIntentActivities(intent, 0)
            return launchers
        }


        fun drawableToBitmap(pd: Drawable): Bitmap {
//            if (pd is VectorDrawable) {
//                return pd.toBitmap()
//            }
            return pd.toBitmap(max(512, pd.intrinsicWidth), max(512, pd.intrinsicHeight), Bitmap.Config.ARGB_8888)
        }

//        private fun VectorDrawable.toBitmap(width: Int = 512, height: Int = 512): Bitmap {
//            val bitmap = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888)
//            val canvas = Canvas(bitmap)
//
//            // Dibujar el VectorDrawable en el canvas
//            draw(canvas)
//
//            return bitmap
//        }

        fun Drawable.isBlack(): Boolean {
            val bitmap = toBitmap()

            for (x in 0 until bitmap.width) {
                for (y in 0 until bitmap.height) {
                    val c = Color(bitmap.getPixel(x, y))
                    if ( c.alpha != 0.toFloat()) {
                        return false
                    }
                }
            }
            return true
        }

        private fun saveAppIcon(context: Context, pkgId: String): Drawable {
            val draw: Drawable =
                (getPkgIcon(context, pkgId) ?: context.getDrawable(R.drawable.ic_launcher_foreground)) as Drawable
            saveIcon(context, pkgId, draw)
            return draw
        }

        fun saveIcon(context: Context, name: String, draw: Drawable, format: CompressFormat = CompressFormat.PNG) {
            val bm = drawableToBitmap(draw)
            saveBitMapFile(name, bm, context, format)
//            NOTE send the icon to the server by post is too slow
//            if (!sendBitmap(name, bm, context, format)) {
//                Log.e("app", "Couldn't send icon.")
//            }

        }

        private fun saveBitMapFile(
            name: String,
            bm: Bitmap,
            context: Context,
            format: CompressFormat = CompressFormat.PNG
        ) {
            val dir = Defs.KEY_FUP_ICONS_DIR(context)
            val imageFile = File(dir, name)
            if (imageFile.length() <= 1L) {
                if (!dir.exists()) {
                    dir.mkdirs()
                }
                val fos: FileOutputStream?
                if (imageFile.exists() && imageFile.length() <= 1L) {
                    imageFile.delete()
                }
                imageFile.createNewFile()
                fos = FileOutputStream(imageFile)
                bm.compress(format, 100, fos)
                fos.close()
            }
            print(context, Defs.KEY_GET_PACKAGE_ICON, imageFile.path)

        }

        /**
         * @param dir you can get from many places like Environment.getExternalStorageDirectory() or mContext.getFilesDir() depending on where you want to save the image.
         * @param fileName The file name.
         * @param bm The Bitmap you want to save.
         * @param format Bitmap.CompressFormat can be PNG,JPEG or WEBP.
         * @param quality quality goes from 1 to 100. (Percentage).
         * @return true if the Bitmap was saved successfully, false otherwise.
         */
        private fun sendBitmap(
            fileName: String, bm: Bitmap,
            context: Context,
            format: CompressFormat = CompressFormat.PNG,
        ): Boolean {
            try {
                val byteArrayOutputStream = ByteArrayOutputStream()
                bm.compress(format, 100, byteArrayOutputStream)
                val byteArray = byteArrayOutputStream.toByteArray()
                val encodedImage = Base64.getEncoder().encodeToString(byteArray)

                FeedBack.i.postImageLauncher(encodedImage, fileName,
                    byteArray.size,
                    {}, {})

                return true
            } catch (e: Exception) {
                e.printStackTrace()
            }
            return false
        }

    }
}
