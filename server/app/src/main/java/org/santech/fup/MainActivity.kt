package org.santech.fup

import android.content.Intent
import android.graphics.drawable.Drawable
import android.os.Bundle
import android.os.Handler
import android.os.Looper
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
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.unit.dp
import androidx.core.graphics.drawable.toBitmap
import org.json.JSONObject
import org.santech.fup.ui.theme.FUPTheme

class MainActivity : ComponentActivity(), UpdaterInterface {
    private var iconBitmap by mutableStateOf<ImageBitmap?>(null)
    private var notifEnabled by mutableStateOf(false)
    private var notPaired by mutableStateOf(false)
    private val mainHandler = Handler(Looper.getMainLooper())
    private val clearIcon = Runnable { iconBitmap = null }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        NotificationService.updater = this
        FeedBack.init(applicationContext)
        Pairing.listener = Runnable { mainHandler.post { notPaired = isNotPaired() } }
        notPaired = isNotPaired()
        setContent {
            FUPTheme {
                Surface(modifier = Modifier.fillMaxSize(), color = MaterialTheme.colorScheme.background) {
                    val defaultIcon = remember { getIcon() }
                    Column {
                        if (notPaired) {
                            Text(
                                "Not paired: connect the phone to FUP on the desktop",
                                color = MaterialTheme.colorScheme.error,
                                modifier = Modifier.padding(16.dp)
                            )
                        }
                        Button(onClick = { testNotification() }) {
                            Text("Create Notification")
                        }
                        Button(onClick = { openNotificationAccessSettings() }) {
                            Text("Check Notification Access: $notifEnabled")
                        }
                        (iconBitmap ?: defaultIcon)?.let {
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
    }

    private fun testNotification() = DebugTools.postTestNotification(this)

    override fun onDestroy() {
        mainHandler.removeCallbacks(clearIcon)
        Pairing.listener = null
        if (NotificationService.updater === this) {
            NotificationService.updater = null
        }
        super.onDestroy()
    }

    private fun getIcon(): ImageBitmap? =
        getDrawable(R.mipmap.ic_launcher_foreground)?.toBitmap(512, 512)?.asImageBitmap()

    override fun onResume() {
        super.onResume()
        notifEnabled = MsgHelper.isNotificationServiceEnabled(this)
        mainHandler.removeCallbacks(clearIcon)
        mainHandler.postDelayed(clearIcon, 1000)
        FeedBack.i.postNotifStatus(JSONObject().put("notifStatus", notifEnabled.toString()).toString())
        CallMonitor.refresh(this)
        Handshake.request(this)
        notPaired = isNotPaired()
    }

    /** Only claim "not paired" once the desktop has answered /hello, so a v1 desktop never sees it. */
    private fun isNotPaired(): Boolean = Pairing.probed && Pairing.state == PairState.UNPAIRED

    override fun onPause() {
        mainHandler.removeCallbacks(clearIcon)
        super.onPause()
    }

    private fun openNotificationAccessSettings() {
        startActivity(Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS))
    }

    /** Callable from any thread: Compose state is only touched on the main thread. */
    override fun updateApp(packageName: String?, icon: Drawable?) {
        mainHandler.post {
            iconBitmap = icon?.toBitmap()?.asImageBitmap()
        }
    }

    companion object {
        const val NOTIFICATION_CHANNEL_ID = "10001"
    }
}
