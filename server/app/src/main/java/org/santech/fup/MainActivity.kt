package org.santech.fup

import android.content.Context
import android.content.pm.PackageManager
import android.graphics.drawable.Drawable
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import org.json.JSONObject
import org.santech.fup.ui.HomeActions
import org.santech.fup.ui.HomeScreen
import org.santech.fup.ui.MirroredNotification
import org.santech.fup.ui.SetupChecker
import org.santech.fup.ui.SetupId
import org.santech.fup.ui.SetupSnapshot
import org.santech.fup.ui.SystemScreens
import org.santech.fup.ui.XiaomiScreen
import org.santech.fup.ui.theme.FUPTheme

class MainActivity : ComponentActivity(), UpdaterInterface {
    private var snapshot by mutableStateOf(SetupSnapshot())
    private var message by mutableStateOf<String?>(null)
    private val mainHandler = Handler(Looper.getMainLooper())

    /** Plain UI preferences (no secrets): when the desktop was last seen paired. */
    private lateinit var uiPrefs: android.content.SharedPreferences
    private var onboardingCompleted by mutableStateOf(false)
    private var onboardingPageIndex by mutableStateOf(0)
    private var lastMirrored: MirroredNotification? = null
    private val permanentlyDenied = mutableSetOf<SetupId>()
    private var pendingPermission: SetupId? = null

    private val permissionLauncher =
        registerForActivityResult(ActivityResultContracts.RequestPermission()) { granted ->
            val id = pendingPermission
            pendingPermission = null
            if (id != null && !granted) {
                // After the second refusal Android stops showing the dialog: only app info can fix it.
                val perm = id.runtimePermission
                if (perm != null && !shouldShowRequestPermissionRationale(perm)) permanentlyDenied.add(id)
            } else if (id != null) {
                permanentlyDenied.remove(id)
            }
            CallMonitor.refresh(this)
            refresh()
        }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        uiPrefs = getSharedPreferences(UI_PREFS, Context.MODE_PRIVATE)
        onboardingCompleted = uiPrefs.getBoolean(KEY_ONBOARDING_COMPLETED, false)
        onboardingPageIndex = uiPrefs.getInt(KEY_ONBOARDING_PAGE, 0).coerceAtLeast(0)
        NotificationService.updater = this
        FeedBack.init(applicationContext)
        Pairing.listener = Runnable { mainHandler.post { refresh() } }
        refresh()
        val actions = HomeActions(
            onSetupAction = ::onSetupAction,
            onCheckConnection = {
                message = getString(R.string.status_checking_done)
                Handshake.request(this, force = true)
                mainHandler.postDelayed({ refresh() }, 1500)
            },
            onOpenAppInfo = { open(SystemScreens.openAppInfo(this)) },
            onOpenNotificationSettings = { open(SystemScreens.openAppNotificationSettings(this)) },
            onAboutPhone = { open(SystemScreens.openAboutPhone(this)) },
            onXiaomi = { screen ->
                open(
                    when (screen) {
                        XiaomiScreen.AUTOSTART -> SystemScreens.openXiaomiAutostart(this)
                        XiaomiScreen.BATTERY -> SystemScreens.openXiaomiBattery(this)
                        XiaomiScreen.PERMISSIONS -> SystemScreens.openXiaomiPermissions(this)
                        XiaomiScreen.DEVELOPER -> SystemScreens.openDeveloperOptions(this)
                    }
                )
            },
            onOnboardingBack = ::onboardingBack,
            onOnboardingNext = ::onboardingNext,
            onOnboardingSkip = ::onboardingSkip,
            onReopenOnboarding = ::reopenOnboarding,
            onOnboardingComplete = ::completeOnboarding,
            // The debug build has the rich QA notification; release has the plain stub. Both are harmless.
            onSendTestNotification = if (SetupChecker.isDebuggable(this)) ({
                DebugTools.postTestNotification(this)
                message = getString(R.string.about_test_sent)
            }) else null
        )
        setContent {
            FUPTheme {
                HomeScreen(
                    snapshot = snapshot,
                    onboardingCompleted = onboardingCompleted,
                    onboardingPageIndex = onboardingPageIndex,
                    appVersion = versionName(),
                    contractVersion = Defs.CONTRACT_VERSION,
                    message = message,
                    onMessageShown = { message = null },
                    actions = actions
                )
            }
        }
    }

    private fun saveOnboardingPage(index: Int) {
        onboardingPageIndex = index
        uiPrefs.edit().putInt(KEY_ONBOARDING_PAGE, index).apply()
    }

    private fun completeOnboarding() {
        onboardingCompleted = true
        uiPrefs.edit()
            .putBoolean(KEY_ONBOARDING_COMPLETED, true)
            .putInt(KEY_ONBOARDING_PAGE, 0)
            .apply()
        onboardingPageIndex = 0
    }

    private fun reopenOnboarding() {
        onboardingCompleted = false
        uiPrefs.edit().putBoolean(KEY_ONBOARDING_COMPLETED, false).apply()
        saveOnboardingPage(0)
    }

    private fun onboardingNext() {
        val pages = snapshot.pages
        if (pages.isEmpty()) {
            completeOnboarding()
            return
        }
        val current = onboardingPageIndex.coerceIn(0, pages.lastIndex)
        saveOnboardingPage((current + 1).coerceAtMost(pages.lastIndex))
    }

    private fun onboardingBack() {
        val pages = snapshot.pages
        if (pages.isEmpty()) return
        val current = onboardingPageIndex.coerceIn(0, pages.lastIndex)
        saveOnboardingPage((current - 1).coerceAtLeast(0))
    }

    private fun onboardingSkip() {
        val pages = snapshot.pages
        val current = onboardingPageIndex.coerceIn(0, pages.lastIndex)
        if (pages[current].skippable) onboardingNext()
    }

    private fun onSetupAction(id: SetupId) {
        when (id) {
            SetupId.NOTIFICATION_ACCESS -> open(SystemScreens.openListenerSettings(this))
            SetupId.BATTERY ->
                open(if (snapshot.isGranted(id)) SystemScreens.openBatterySettings(this) else SystemScreens.requestBatteryExemption(this))
            SetupId.USB_DEBUGGING -> open(SystemScreens.openDeveloperOptions(this))
            else -> {
                val perm = id.runtimePermission ?: return
                if (id in permanentlyDenied) {
                    open(SystemScreens.openAppInfo(this))
                } else {
                    pendingPermission = id
                    permissionLauncher.launch(perm)
                }
            }
        }
    }

    /** Tells the user when a system screen could not be opened on this phone. */
    private fun open(opened: Boolean) {
        if (!opened) message = getString(R.string.error_cannot_open)
    }

    private fun versionName(): String = try {
        packageManager.getPackageInfo(packageName, 0).versionName.orEmpty()
    } catch (e: Exception) {
        ""
    }

    /** Rebuilds the immutable UI state from the live system state. Main thread only. */
    private fun refresh() {
        val paired = Pairing.state == PairState.PAIRED || Pairing.state == PairState.LEGACY
        if (paired) uiPrefs.edit().putLong(KEY_LAST_CONNECTED, System.currentTimeMillis()).apply()
        // A permission that is granted again (for example from app info) is no longer "denied for good".
        permanentlyDenied.removeAll { SetupChecker.isGranted(this, it) }
        snapshot = SetupSnapshot(
            granted = SetupId.values().associateWith { SetupChecker.isGranted(this, it) },
            pairState = Pairing.state,
            probed = Pairing.probed,
            lastConnectedAt = uiPrefs.getLong(KEY_LAST_CONNECTED, 0L),
            lastMirrored = lastMirrored,
            developerOptionsEnabled = SetupChecker.developerOptionsEnabled(this),
            isXiaomiFamily = SetupChecker.isXiaomiFamily(),
            permanentlyDenied = permanentlyDenied.toSet()
        )
    }

    override fun onDestroy() {
        mainHandler.removeCallbacksAndMessages(null)
        Pairing.listener = null
        if (NotificationService.updater === this) {
            NotificationService.updater = null
        }
        super.onDestroy()
    }

    override fun onResume() {
        super.onResume()
        val notifEnabled = MsgHelper.isNotificationServiceEnabled(this)
        FeedBack.i.postNotifStatus(JSONObject().put("notifStatus", notifEnabled.toString()).toString())
        CallMonitor.refresh(this)
        Handshake.request(this)
        CompanionUpdater.launchIfPending(this)
        refresh()
    }

    /** Callable from any thread: Compose state is only touched on the main thread. */
    override fun updateApp(packageName: String?, icon: Drawable?) {
        if (packageName == null || icon == null) return
        mainHandler.post {
            lastMirrored = MirroredNotification(appLabel(packageName), System.currentTimeMillis())
            refresh()
        }
    }

    private fun appLabel(pkg: String): String = try {
        packageManager.getApplicationLabel(packageManager.getApplicationInfo(pkg, 0)).toString().take(60)
    } catch (e: PackageManager.NameNotFoundException) {
        pkg.take(60)
    }

    companion object {
        const val NOTIFICATION_CHANNEL_ID = "10001"
        private const val UI_PREFS = "fup_ui"
        private const val KEY_LAST_CONNECTED = "lastConnectedAt"
        private const val KEY_ONBOARDING_COMPLETED = "onboarding_completed"
        private const val KEY_ONBOARDING_PAGE = "onboarding_page"
    }
}
