package org.santech.fup.desktop

import android.os.Bundle
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import org.santech.fup.R

/** FUP Desktop: the shell (status bar, taskbar, Start panel) drawn on a scrcpy virtual display. */
class DesktopShellActivity : ComponentActivity() {
    private val apps = mutableStateOf<List<DesktopApp>>(emptyList())
    private val pinned = mutableStateListOf<String>()
    private val running = mutableStateListOf<DesktopApp>()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        apps.value = DesktopApps.load(this)
        pinned.addAll(DesktopApps.pinned(this))
        setContent {
            DesktopShellScreen(
                apps = apps.value,
                pinned = pinned,
                running = running,
                onLaunch = ::launch,
                onWindowAction = { app, action ->
                    DesktopLauncher.windowAction(app, display?.displayId ?: 0, action)
                },
                onTogglePin = ::togglePin,
                onHome = ::bringToFront,
            )
        }
    }

    private fun launch(app: DesktopApp) {
        val displayId = display?.displayId ?: 0
        if (!DesktopLauncher.launch(app, displayId)) {
            Toast.makeText(this, R.string.desktop_not_connected, Toast.LENGTH_SHORT).show()
            return
        }
        if (running.none { it.key == app.key }) running.add(app)
    }

    /** Home button: brings the shell back over the apps, on this same display. */
    private fun bringToFront() {
        val intent = android.content.Intent(this, DesktopShellActivity::class.java)
            .addFlags(android.content.Intent.FLAG_ACTIVITY_REORDER_TO_FRONT)
        val options = android.app.ActivityOptions.makeBasic()
            .setLaunchDisplayId(display?.displayId ?: 0)
        startActivity(intent, options.toBundle())
    }

    private fun togglePin(app: DesktopApp) {
        if (!pinned.remove(app.key)) pinned.add(app.key)
        DesktopApps.setPinned(this, pinned.toList())
    }

    override fun onNewIntent(intent: android.content.Intent) {
        super.onNewIntent(intent)
        apps.value = DesktopApps.load(this)
    }
}
