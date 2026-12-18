package org.santech.fup

import android.app.Activity
import android.content.ActivityNotFoundException
import android.os.Bundle
import android.widget.Toast

/**
 * No-UI hop: sends the user to the "install unknown apps" setting when FUP may not install yet,
 * then to Android's installer, which asks for the confirmation.
 */
class UpdateInstallActivity : Activity() {
    private var waitingForSetting = false
    private var started = false

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
    }

    override fun onResume() {
        super.onResume()
        if (!started) {
            started = true
            // Only a resumed (visible) start counts: one Android blocked in the background never gets here.
            CompanionUpdater.clearPending()
            proceed()
        } else if (waitingForSetting) {
            waitingForSetting = false
            proceed()
        }
    }

    private fun proceed() {
        if (!CompanionUpdater.pendingIsUpgrade(this)) {
            finish()
            return
        }
        if (!CompanionUpdater.canInstall(this)) {
            Toast.makeText(this, R.string.update_allow_installs, Toast.LENGTH_LONG).show()
            waitingForSetting = true
            try {
                startActivity(CompanionUpdater.settingsIntent(this))
            } catch (e: ActivityNotFoundException) {
                waitingForSetting = false
                finish()
            }
            return
        }
        try {
            CompanionUpdater.installIntent(this)?.let { startActivity(it) }
        } catch (e: ActivityNotFoundException) {
            Toast.makeText(this, R.string.update_no_installer, Toast.LENGTH_LONG).show()
        }
        finish()
    }
}
