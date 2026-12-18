package org.santech.fup.ui

import android.Manifest
import android.app.Activity
import android.content.ActivityNotFoundException
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.content.pm.ApplicationInfo
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.os.PowerManager
import android.provider.Settings
import androidx.core.content.ContextCompat
import org.santech.fup.MsgHelper
import org.santech.fup.PairState

/** Every step of the setup checklist. Order here is the order of the cards inside each section. */
enum class SetupId(val runtimePermission: String? = null) {
    NOTIFICATION_ACCESS,
    POST_NOTIFICATIONS(Manifest.permission.POST_NOTIFICATIONS),
    PHONE_STATE(Manifest.permission.READ_PHONE_STATE),
    ANSWER_CALLS(Manifest.permission.ANSWER_PHONE_CALLS),
    CALL_LOG(Manifest.permission.READ_CALL_LOG),
    CONTACTS(Manifest.permission.READ_CONTACTS),
    BATTERY,
    USB_DEBUGGING;

    /** Whether this step exists on the running Android version. */
    val applicable: Boolean
        get() = when (this) {
            POST_NOTIFICATIONS -> Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU
            ANSWER_CALLS -> Build.VERSION.SDK_INT >= Build.VERSION_CODES.O
            else -> true
        }
}

/** The last notification FUP saw, for the "last mirrored" line. Only the app label is kept, never the text. */
data class MirroredNotification(val appLabel: String, val atMillis: Long)

/**
 * Pages of the onboarding flow, in display order (the enum order is the page order).
 * [ids] are the checklist items a page asks for; pages without ids are informational.
 */
enum class OnboardingPage(val ids: List<SetupId>, val skippable: Boolean) {
    WELCOME(emptyList(), false),
    LISTENER(listOf(SetupId.NOTIFICATION_ACCESS), false),
    POST_NOTIFICATIONS(listOf(SetupId.POST_NOTIFICATIONS), true),
    CALL_STATE(listOf(SetupId.PHONE_STATE), true),
    CALL_ANSWER(listOf(SetupId.ANSWER_CALLS), true),
    CALL_LOG(listOf(SetupId.CALL_LOG), true),
    CONTACTS(listOf(SetupId.CONTACTS), true),
    BATTERY(listOf(SetupId.BATTERY), true),
    // Optional now: the Wi-Fi pairing needs no USB debugging.
    USB(listOf(SetupId.USB_DEBUGGING), true),
    XIAOMI(emptyList(), true),
    DONE(emptyList(), false);

    /** Whether the page applies on this phone and Android version. */
    fun applicable(snapshot: SetupSnapshot): Boolean = when (this) {
        XIAOMI -> snapshot.isXiaomiFamily
        else -> ids.isEmpty() || ids.any { it.applicable }
    }

    /** True when the page has something the app can read back (everything except the hints). */
    val detectable: Boolean get() = ids.isNotEmpty()

    /** True when every applicable item of the page is granted. Informational pages are never "complete". */
    fun complete(snapshot: SetupSnapshot): Boolean =
        detectable && ids.filter { it.applicable }.all { snapshot.isGranted(it) }

    /** Required or recommended pages: the ones that open the onboarding on first run. */
    val triggersFirstRun: Boolean get() = this == LISTENER || this == POST_NOTIFICATIONS
}

/** Immutable view of everything the screens show. Built on the main thread in [MainActivity]. */
data class SetupSnapshot(
    val granted: Map<SetupId, Boolean> = emptyMap(),
    val pairState: PairState = PairState.UNPAIRED,
    val probed: Boolean = false,
    val lastConnectedAt: Long = 0L,
    val lastMirrored: MirroredNotification? = null,
    val developerOptionsEnabled: Boolean = false,
    val isXiaomiFamily: Boolean = false,
    /** Runtime permissions that Android will no longer ask for: the only way is the system app info screen. */
    val permanentlyDenied: Set<SetupId> = emptySet(),
    /** Pages whose step was granted before or is required, and is missing now: shown in the main banner. */
    val attention: List<OnboardingPage> = emptyList(),
) {
    fun isGranted(id: SetupId): Boolean = granted[id] == true

    /** Number of applicable steps this phone already satisfies. */
    val doneCount: Int get() = SetupId.values().count { it.applicable && isGranted(it) }
    /** Number of steps that apply to this phone and Android version. */
    val totalCount: Int get() = SetupId.values().count { it.applicable }
    /** Every applicable step is satisfied. */
    val allDone: Boolean get() = SetupId.values().filter { it.applicable }.all { isGranted(it) }

    /** Pages of the flow for this phone, in order. */
    val pages: List<OnboardingPage> get() = OnboardingPage.values().filter { it.applicable(this) }
}

/** Reads the live state of every checklist item. Cheap enough to run on each resume. */
object SetupChecker {
    fun hasRuntime(context: Context, permission: String): Boolean =
        ContextCompat.checkSelfPermission(context, permission) == PackageManager.PERMISSION_GRANTED

    fun isGranted(context: Context, id: SetupId): Boolean = when (id) {
        SetupId.NOTIFICATION_ACCESS -> MsgHelper.isNotificationServiceEnabled(context)
        SetupId.BATTERY -> isIgnoringBatteryOptimizations(context)
        SetupId.USB_DEBUGGING -> isUsbDebuggingOn(context)
        // Below Android 13 the notification permission does not exist: nothing to ask.
        SetupId.POST_NOTIFICATIONS -> !id.applicable || hasRuntime(context, Manifest.permission.POST_NOTIFICATIONS)
        SetupId.ANSWER_CALLS -> id.applicable && hasRuntime(context, Manifest.permission.ANSWER_PHONE_CALLS)
        else -> hasRuntime(context, id.runtimePermission!!)
    }

    private fun isIgnoringBatteryOptimizations(context: Context): Boolean {
        val pm = context.getSystemService(Context.POWER_SERVICE) as? PowerManager ?: return false
        return pm.isIgnoringBatteryOptimizations(context.packageName)
    }

    private fun isUsbDebuggingOn(context: Context): Boolean = try {
        Settings.Global.getInt(context.contentResolver, Settings.Global.ADB_ENABLED, 0) == 1
    } catch (e: Exception) {
        false
    }

    fun developerOptionsEnabled(context: Context): Boolean = try {
        Settings.Global.getInt(context.contentResolver, Settings.Global.DEVELOPMENT_SETTINGS_ENABLED, 0) == 1
    } catch (e: Exception) {
        false
    }

    fun isXiaomiFamily(): Boolean {
        val names = listOf(Build.MANUFACTURER, Build.BRAND).map { it.orEmpty().lowercase() }
        return names.any { it == "xiaomi" || it == "redmi" || it == "poco" }
    }

    fun isDebuggable(context: Context): Boolean =
        context.applicationInfo.flags and ApplicationInfo.FLAG_DEBUGGABLE != 0
}

/** System screens the cards open. Each launcher returns false when no screen could be opened. */
object SystemScreens {
    private fun Context.pkgUri(): Uri = Uri.fromParts("package", packageName, null)

    /** Tries the intents in order and stops at the first one that opens. Never throws. */
    fun launchFirst(activity: Activity, vararg intents: Intent): Boolean {
        for (intent in intents) {
            try {
                activity.startActivity(intent)
                return true
            } catch (e: ActivityNotFoundException) {
                // try the next one
            } catch (e: SecurityException) {
                // vendor screen that is not exported: try the next one
            }
        }
        return false
    }

    fun appInfoIntent(context: Context): Intent =
        Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, context.pkgUri())

    fun openAppInfo(activity: Activity): Boolean = launchFirst(activity, appInfoIntent(activity))

    fun openListenerSettings(activity: Activity): Boolean = launchFirst(
        activity,
        Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS),
        appInfoIntent(activity)
    )

    fun openAppNotificationSettings(activity: Activity): Boolean = launchFirst(
        activity,
        Intent(Settings.ACTION_APP_NOTIFICATION_SETTINGS).putExtra(Settings.EXTRA_APP_PACKAGE, activity.packageName),
        appInfoIntent(activity)
    )

    /**
     * Uses the one-tap system dialog only when the manifest declares REQUEST_IGNORE_BATTERY_OPTIMIZATIONS;
     * otherwise opens the system list where the user picks FUP.
     */
    fun requestBatteryExemption(activity: Activity): Boolean {
        val declared = try {
            activity.packageManager.getPackageInfo(activity.packageName, PackageManager.GET_PERMISSIONS)
                .requestedPermissions.orEmpty().contains(Manifest.permission.REQUEST_IGNORE_BATTERY_OPTIMIZATIONS)
        } catch (e: Exception) {
            false
        }
        val direct = Intent(Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS, activity.pkgUri())
        val list = Intent(Settings.ACTION_IGNORE_BATTERY_OPTIMIZATION_SETTINGS)
        return if (declared) launchFirst(activity, direct, list, appInfoIntent(activity))
        else launchFirst(activity, list, appInfoIntent(activity))
    }

    fun openBatterySettings(activity: Activity): Boolean = launchFirst(
        activity, Intent(Settings.ACTION_IGNORE_BATTERY_OPTIMIZATION_SETTINGS), appInfoIntent(activity)
    )

    /** Developer options, or About phone when they are still hidden. */
    fun openDeveloperOptions(activity: Activity): Boolean = launchFirst(
        activity,
        Intent(Settings.ACTION_APPLICATION_DEVELOPMENT_SETTINGS),
        Intent(Settings.ACTION_DEVICE_INFO_SETTINGS),
        Intent(Settings.ACTION_SETTINGS)
    )

    fun openAboutPhone(activity: Activity): Boolean = launchFirst(
        activity, Intent(Settings.ACTION_DEVICE_INFO_SETTINGS), Intent(Settings.ACTION_SETTINGS)
    )

    // Xiaomi, Redmi and POCO. These screens are private to the vendor and move between releases,
    // so each one has the generic app info screen as the last resort.

    fun openXiaomiAutostart(activity: Activity): Boolean = launchFirst(
        activity,
        Intent().setComponent(
            ComponentName("com.miui.securitycenter", "com.miui.permcenter.autostart.AutoStartManagementActivity")
        ),
        appInfoIntent(activity)
    )

    fun openXiaomiBattery(activity: Activity): Boolean = launchFirst(
        activity,
        Intent("miui.intent.action.HIDDEN_APPS_CONFIG_ACTIVITY")
            .putExtra("package_name", activity.packageName)
            .putExtra("package_label", activity.applicationInfo.loadLabel(activity.packageManager).toString()),
        Intent().setComponent(
            ComponentName("com.miui.powerkeeper", "com.miui.powerkeeper.ui.HiddenAppsConfigActivity")
        ).putExtra("package_name", activity.packageName),
        Intent(Settings.ACTION_IGNORE_BATTERY_OPTIMIZATION_SETTINGS),
        appInfoIntent(activity)
    )

    fun openXiaomiPermissions(activity: Activity): Boolean = launchFirst(
        activity,
        Intent("miui.intent.action.APP_PERM_EDITOR")
            .setClassName("com.miui.securitycenter", "com.miui.permcenter.permissions.PermissionsEditorActivity")
            .putExtra("extra_pkgname", activity.packageName),
        appInfoIntent(activity)
    )
}
