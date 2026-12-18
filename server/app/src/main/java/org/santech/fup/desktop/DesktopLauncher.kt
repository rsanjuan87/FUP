package org.santech.fup.desktop

import org.json.JSONObject
import org.santech.fup.CommandSocket

/**
 * Starts apps on the shell's display. A normal app cannot start activities on a display created
 * by the shell user, so the request goes to the desktop over the command channel and the desktop
 * runs `adb shell am start --display N -n pkg/activity`.
 */
object DesktopLauncher {
    /** Returns false when the desktop is not connected (nothing was sent). */
    fun launch(app: DesktopApp, displayId: Int): Boolean {
        val msg = JSONObject()
            .put("v", 2)
            .put("type", "launch_on_display")
            .put("id", "p-" + System.nanoTime())
            .put("package", app.pkg)
            .put("activity", app.activity)
            .put("displayId", displayId)
        return CommandSocket.send(msg)
    }

    /** Window controls (left, right, max, center, move_*, close). False when the desktop is not connected. */
    fun windowAction(app: DesktopApp, displayId: Int, action: String): Boolean {
        val msg = JSONObject()
            .put("v", 2)
            .put("type", "window_action")
            .put("id", "w-" + System.nanoTime())
            .put("package", app.pkg)
            .put("action", action)
            .put("displayId", displayId)
        return CommandSocket.send(msg)
    }
}
