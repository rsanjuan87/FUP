package org.santech.fup

import android.app.ActivityOptions
import android.app.NotificationChannel
import android.app.NotificationManager
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.drawable.Drawable
import android.hardware.usb.UsbManager
import android.os.Bundle
import android.provider.Settings
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.foundation.Image
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Button
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.unit.dp
import androidx.core.app.NotificationCompat.Builder
import androidx.core.graphics.drawable.toBitmap
import org.santech.fup.ui.theme.FUPTheme
import java.util.*


class MainActivity : ComponentActivity(), UpdaterInterface {
    private var txt by mutableStateOf("")
    private var iconBitmap by mutableStateOf<ImageBitmap?>(null)
    private var pkgName: String? = null
    private var handled = false

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        NotificationService.updater = this
        FeedBack.init(applicationContext)
        setContent {
            FUPTheme {
                // A surface container using the 'background' color from the theme
                Surface(modifier = Modifier.fillMaxSize(), color = MaterialTheme.colorScheme.background) {
                    Column {
                        Button(onClick = { testNotification() }) {
                            Text("Create Notification")
                        }
                        val notifTF = isNotificationServiceEnabled()
                        Button(onClick = {
                            // Verificar acceso al servicio de escucha de notificaciones
//                            if (!notifTF) {
                                openNotificationAccessSettings()
//                            } else {
                                // El servicio de escucha de notificaciones está habilitado
//                            }
                        }) {
                            Text("Check Notification Access: $notifTF")
                        }
//                        iconBitmap?.let {
//                            Image(bitmap = it, contentDescription = "App Icon")
//                        }
//                        Text(txt)
                        (iconBitmap ?: getIcon())?.let {
                            Image(
                                bitmap = it,
                                contentDescription = "App Icon",
                                modifier = Modifier.fillMaxSize().padding(
                                    if (iconBitmap == null) 50.dp else 150.dp
                                ),
                            )
                        }
                    }
                }
            }
        }

        this.startService(Intent(this, NotificationService::class.java))

        handleIntent(intent)
    }

    private fun testNotification() {

        val mNotificationManager: NotificationManager? =
            getSystemService(NOTIFICATION_SERVICE) as NotificationManager?
        val mBuilder: Builder =
            Builder(this@MainActivity, default_notification_channel_id)
        mBuilder.setContentTitle("My Notification")
        mBuilder.setContentText("Notification Listener Service Example")
        mBuilder.setTicker("Notification Listener Service Example")
        mBuilder.setSmallIcon(R.drawable.ic_launcher_foreground)
        mBuilder.setAutoCancel(true)
        if (android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.O) {
            val importance: Int = NotificationManager.IMPORTANCE_HIGH
            val notificationChannel = NotificationChannel(
                NOTIFICATION_CHANNEL_ID,
                "NOTIFICATION_CHANNEL_NAME",
                importance
            )
            mBuilder.setChannelId(NOTIFICATION_CHANNEL_ID)
            assert(mNotificationManager != null)
            mNotificationManager?.createNotificationChannel(notificationChannel)
        }
        assert(mNotificationManager != null)
        val id = System.currentTimeMillis().toInt()
        mNotificationManager?.notify(
            id,
            mBuilder.build()
        )
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        handleIntent(intent)
    }

    private fun handleIntent(intent: Intent) {
        try {
            val pkg = intent.getStringExtra("package") ?: return
            val appInfo = packageManager.getApplicationInfo(pkg, 0)
            val appIcon = packageManager.getApplicationIcon(appInfo)
            NotificationService.updater?.updateApp(pkg, appIcon)

            val acty = intent.getStringExtra("activity")

            handled = false

            val options = ActivityOptions.makeBasic()
            if (android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.O) {
                val displayId = intent.getStringExtra("display")?.toIntOrNull() ?: 0
                options.setLaunchDisplayId(displayId)
            }
            val bundle = options.toBundle()

            if (!acty.isNullOrEmpty() && acty != "null") {
                try {
                    val i = Intent(Intent.ACTION_MAIN).apply {
                        addCategory(Intent.CATEGORY_LAUNCHER)
                        component = ComponentName(pkg, acty)
                        flags = Intent.FLAG_ACTIVITY_NEW_TASK
                    }
                    startActivity(i, bundle)
                    return
                } catch (e: Exception) {
                    e.printStackTrace()
                }
            }
            // single fallback: default launch intent
            val fallback = packageManager.getLaunchIntentForPackage(pkg) ?: return
            fallback.flags = Intent.FLAG_ACTIVITY_NEW_TASK
            startActivity(fallback, bundle)
        } catch (e: PackageManager.NameNotFoundException) {
            e.printStackTrace()
        } catch (e: Exception) {
            e.printStackTrace()
        }
    }

    override fun onDestroy() {
        if (NotificationService.updater === this) {
            NotificationService.updater = null
        }
        super.onDestroy()
    }


    private fun getIcon(): ImageBitmap? {
        return getDrawable(R.mipmap.ic_launcher_foreground)?.toBitmap(1024, 1024)?.asImageBitmap()
    }

    private fun isNotificationServiceEnabled(): Boolean {
        val pkgName = packageName
        val flat = Settings.Secure.getString(contentResolver, "enabled_notification_listeners")
        if (!flat.isNullOrEmpty()) {
            val names = flat.split(":").toTypedArray()
            for (name in names) {
                val componentName = ComponentName.unflattenFromString(name)
                if (componentName != null && componentName.packageName == pkgName) {
                    return true
                }
            }
        }
        return false
    }

    override fun onResume() {
        super.onResume()
        Timer().schedule(object : TimerTask() {
            override fun run() {
                iconBitmap = null
            }
        }, 1000)
        if (!handled && intent.extras?.getString("package") != null) {
            handled = true;
            return;
        }
        try {

            FeedBack.i.postNotifStatus(
                "{ " +
                        "\"notifStatus\": \"${isNotificationServiceEnabled()}\"" +
                        " }"
            )
        } catch (e: Exception) {
            e.printStackTrace()
        }
    }

    fun openNotificationAccessSettings() {
        // El servicio de escucha de notificaciones no está habilitado, redirigir para habilitar
        val intent = Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS)
        startActivity(intent)
    }

    companion object {
        const val NOTIFICATION_CHANNEL_ID = "10001"
        private const val default_notification_channel_id = "default"
    }

    override fun updateApp(packageName: String?, icon: Drawable?) {
        txt += (" \n $packageName")
        val bitmap = icon?.toBitmap()
        val imageBitmap = bitmap?.asImageBitmap()
        iconBitmap = imageBitmap
        pkgName = packageName
    }
}



