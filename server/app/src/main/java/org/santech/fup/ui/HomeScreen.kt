@file:OptIn(ExperimentalMaterial3Api::class, ExperimentalLayoutApi::class)

package org.santech.fup.ui

import android.os.Build
import android.text.format.DateUtils
import androidx.annotation.DrawableRes
import androidx.annotation.StringRes
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyListScope
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilledTonalButton
import androidx.compose.material3.Icon
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.nestedscroll.nestedScroll
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import org.santech.fup.PairState
import org.santech.fup.R
import org.santech.fup.ui.theme.statusColors

/** Vendor screens reachable from the Xiaomi card. */
enum class XiaomiScreen { AUTOSTART, BATTERY, PERMISSIONS, DEVELOPER }

/** Everything the home screen can ask the activity to do. */
class HomeActions(
    val onSetupAction: (SetupId) -> Unit,
    val onCheckConnection: () -> Unit,
    val onOpenAppInfo: () -> Unit,
    val onOpenNotificationSettings: () -> Unit,
    val onAboutPhone: () -> Unit,
    val onXiaomi: (XiaomiScreen) -> Unit,
    /** Null when test notifications are not available (release builds). */
    val onSendTestNotification: (() -> Unit)?,
)

private val ScreenPadding = 16.dp
private val CardGap = 12.dp
private val WideBreakpoint = 840.dp
private val MaxContentWidth = 640.dp

@Composable
fun HomeScreen(
    snapshot: SetupSnapshot,
    appVersion: String,
    contractVersion: Int,
    message: String?,
    onMessageShown: () -> Unit,
    actions: HomeActions,
) {
    val snackbar = remember { SnackbarHostState() }
    LaunchedEffect(message) {
        if (message != null) {
            snackbar.showSnackbar(message)
            onMessageShown()
        }
    }
    val scroll = TopAppBarDefaults.pinnedScrollBehavior()
    Scaffold(
        modifier = Modifier.nestedScroll(scroll.nestedScrollConnection),
        containerColor = MaterialTheme.colorScheme.background,
        snackbarHost = { SnackbarHost(snackbar) },
        topBar = {
            TopAppBar(
                title = {
                    Column {
                        Text(stringResource(R.string.home_title), style = MaterialTheme.typography.titleLarge)
                        Text(
                            stringResource(R.string.home_subtitle),
                            style = MaterialTheme.typography.bodyMedium,
                            color = MaterialTheme.colorScheme.onSurfaceVariant
                        )
                    }
                },
                navigationIcon = { BrandMark(Modifier.padding(start = 16.dp, end = 4.dp)) },
                scrollBehavior = scroll,
                colors = TopAppBarDefaults.topAppBarColors(
                    containerColor = MaterialTheme.colorScheme.background,
                    scrolledContainerColor = MaterialTheme.colorScheme.surfaceVariant
                )
            )
        }
    ) { padding ->
        BoxWithConstraints(Modifier.fillMaxSize().padding(padding)) {
            val wide = maxWidth >= WideBreakpoint
            if (wide) {
                Row(
                    Modifier.fillMaxSize().padding(horizontal = ScreenPadding),
                    horizontalArrangement = Arrangement.spacedBy(CardGap)
                ) {
                    LazyColumn(
                        Modifier.weight(0.42f).fillMaxSize(),
                        contentPadding = PaddingValues(vertical = ScreenPadding),
                        verticalArrangement = Arrangement.spacedBy(CardGap)
                    ) {
                        statusSection(snapshot, actions)
                        aboutSection(appVersion, contractVersion, actions)
                    }
                    LazyColumn(
                        Modifier.weight(0.58f).fillMaxSize(),
                        contentPadding = PaddingValues(vertical = ScreenPadding),
                        verticalArrangement = Arrangement.spacedBy(CardGap)
                    ) {
                        checklistSection(snapshot, actions)
                    }
                }
            } else {
                Box(Modifier.fillMaxSize(), contentAlignment = Alignment.TopCenter) {
                    LazyColumn(
                        Modifier.widthIn(max = MaxContentWidth).fillMaxSize(),
                        contentPadding = PaddingValues(horizontal = ScreenPadding, vertical = ScreenPadding),
                        verticalArrangement = Arrangement.spacedBy(CardGap)
                    ) {
                        statusSection(snapshot, actions)
                        checklistSection(snapshot, actions)
                        aboutSection(appVersion, contractVersion, actions)
                    }
                }
            }
        }
    }
}

// ---------------------------------------------------------------- brand

@Composable
private fun BrandMark(modifier: Modifier = Modifier) {
    Box(
        modifier
            .size(40.dp)
            .clip(RoundedCornerShape(12.dp))
            .background(Color.White),
        contentAlignment = Alignment.Center
    ) {
        Image(
            painter = painterResource(R.drawable.ic_launcher_art),
            contentDescription = stringResource(R.string.cd_app_icon),
            modifier = Modifier.size(40.dp)
        )
    }
}

// ---------------------------------------------------------------- status

private enum class Tone { OK, WARNING, NEUTRAL }

@Composable
private fun toneColor(tone: Tone): Color = when (tone) {
    Tone.OK -> MaterialTheme.statusColors.success
    Tone.WARNING -> MaterialTheme.statusColors.warning
    Tone.NEUTRAL -> MaterialTheme.colorScheme.primary
}

private fun LazyListScope.statusSection(snapshot: SetupSnapshot, actions: HomeActions) {
    item(key = "status") { StatusCard(snapshot, actions) }
}

@Composable
private fun StatusCard(snapshot: SetupSnapshot, actions: HomeActions) {
    val (tone, icon, title, detail) = when {
        snapshot.pairState == PairState.PAIRED ->
            StatusText(Tone.OK, R.drawable.ic_check_circle, R.string.status_paired, R.string.status_paired_detail)
        snapshot.pairState == PairState.LEGACY ->
            StatusText(Tone.OK, R.drawable.ic_check_circle, R.string.status_legacy, R.string.status_legacy_detail)
        !snapshot.probed ->
            StatusText(Tone.NEUTRAL, R.drawable.ic_refresh, R.string.status_searching, R.string.status_searching_detail)
        snapshot.pairState == PairState.PENDING ->
            StatusText(Tone.WARNING, R.drawable.ic_warning, R.string.status_pending, R.string.status_pending_detail)
        else ->
            StatusText(Tone.WARNING, R.drawable.ic_warning, R.string.status_unpaired, R.string.status_unpaired_detail)
    }
    val color = toneColor(tone)
    Card(
        modifier = Modifier.fillMaxWidth(),
        shape = RoundedCornerShape(24.dp),
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceVariant)
    ) {
        Column(Modifier.padding(20.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(16.dp)) {
                Box(
                    Modifier.size(48.dp).clip(CircleShape).background(MaterialTheme.colorScheme.surface),
                    contentAlignment = Alignment.Center
                ) {
                    Icon(painterResource(icon), contentDescription = null, tint = color, modifier = Modifier.size(28.dp))
                }
                Column(Modifier.weight(1f)) {
                    Text(
                        stringResource(R.string.status_title),
                        style = MaterialTheme.typography.labelMedium,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                    Text(stringResource(title), style = MaterialTheme.typography.titleLarge)
                }
            }
            Text(
                stringResource(detail),
                style = MaterialTheme.typography.bodyMedium,
                color = MaterialTheme.colorScheme.onSurfaceVariant
            )
            val seen = snapshot.lastConnectedAt
            Text(
                if (seen > 0) stringResource(R.string.status_last_seen, relativeTime(seen))
                else stringResource(R.string.status_never_seen),
                style = MaterialTheme.typography.labelLarge
            )
            snapshot.lastMirrored?.let {
                Text(
                    stringResource(R.string.status_last_notification, it.appLabel, relativeTime(it.atMillis)),
                    style = MaterialTheme.typography.bodyMedium,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
            }
            FilledTonalButton(
                onClick = actions.onCheckConnection,
                modifier = Modifier.heightIn(min = 48.dp)
            ) {
                Icon(painterResource(R.drawable.ic_refresh), contentDescription = null, modifier = Modifier.size(18.dp))
                Spacer(Modifier.size(8.dp))
                Text(stringResource(R.string.status_check_now))
            }
        }
    }
}

private data class StatusText(
    val tone: Tone,
    @DrawableRes val icon: Int,
    @StringRes val title: Int,
    @StringRes val detail: Int,
)

@Composable
private fun relativeTime(millis: Long): String =
    DateUtils.getRelativeTimeSpanString(millis, System.currentTimeMillis(), DateUtils.MINUTE_IN_MILLIS).toString()

// ---------------------------------------------------------------- checklist

private enum class Level(@StringRes val label: Int) {
    REQUIRED(R.string.setup_required),
    RECOMMENDED(R.string.setup_recommended),
    OPTIONAL(R.string.setup_optional)
}

private class StepSpec(
    val id: SetupId,
    @StringRes val title: Int,
    @StringRes val why: Int,
    @DrawableRes val icon: Int,
    val level: Level,
    @StringRes val actionLabel: Int,
    /** True when the action leaves the app for a system screen. */
    val opensSystem: Boolean,
)

private val BasicSteps = listOf(
    StepSpec(SetupId.NOTIFICATION_ACCESS, R.string.perm_listener_title, R.string.perm_listener_why,
        R.drawable.ic_notifications, Level.REQUIRED, R.string.action_open_settings, true),
    StepSpec(SetupId.POST_NOTIFICATIONS, R.string.perm_post_title, R.string.perm_post_why,
        R.drawable.ic_send, Level.RECOMMENDED, R.string.action_grant, false),
)
private val CallSteps = listOf(
    StepSpec(SetupId.PHONE_STATE, R.string.perm_phone_title, R.string.perm_phone_why,
        R.drawable.ic_call, Level.OPTIONAL, R.string.action_grant, false),
    StepSpec(SetupId.ANSWER_CALLS, R.string.perm_answer_title, R.string.perm_answer_why,
        R.drawable.ic_call, Level.OPTIONAL, R.string.action_grant, false),
    StepSpec(SetupId.CALL_LOG, R.string.perm_calllog_title, R.string.perm_calllog_why,
        R.drawable.ic_call_log, Level.OPTIONAL, R.string.action_grant, false),
    StepSpec(SetupId.CONTACTS, R.string.perm_contacts_title, R.string.perm_contacts_why,
        R.drawable.ic_contacts, Level.OPTIONAL, R.string.action_grant, false),
)
private val ReliabilitySteps = listOf(
    StepSpec(SetupId.BATTERY, R.string.perm_battery_title, R.string.perm_battery_why,
        R.drawable.ic_battery, Level.OPTIONAL, R.string.action_open_settings, true),
)
private val ConnectionSteps = listOf(
    StepSpec(SetupId.USB_DEBUGGING, R.string.perm_usb_title, R.string.perm_usb_why,
        R.drawable.ic_usb, Level.REQUIRED, R.string.perm_usb_open, true),
)

private fun LazyListScope.checklistSection(snapshot: SetupSnapshot, actions: HomeActions) {
    item(key = "progress") { ProgressCard(snapshot) }
    stepGroup("basics", R.string.setup_section_basics, null, BasicSteps, snapshot, actions)
    stepGroup("connection", R.string.setup_section_connection, null, ConnectionSteps, snapshot, actions)
    if (snapshot.isXiaomiFamily) {
        item(key = "xiaomi") { XiaomiCard(actions) }
    }
    stepGroup("reliability", R.string.setup_section_reliability, null, ReliabilitySteps, snapshot, actions)
    stepGroup("calls", R.string.setup_section_calls, R.string.setup_section_calls_detail, CallSteps, snapshot, actions)
}

private fun LazyListScope.stepGroup(
    key: String,
    @StringRes title: Int,
    @StringRes detail: Int?,
    steps: List<StepSpec>,
    snapshot: SetupSnapshot,
    actions: HomeActions,
) {
    val visible = steps.filter { it.id.applicable }
    if (visible.isEmpty()) return
    item(key = "h_$key") { SectionHeader(title, detail) }
    visible.forEach { spec ->
        item(key = spec.id.name) { StepCard(spec, snapshot, actions) }
    }
}

@Composable
private fun SectionHeader(@StringRes title: Int, @StringRes detail: Int?) {
    Column(Modifier.padding(top = 8.dp, start = 4.dp)) {
        Text(
            stringResource(title),
            style = MaterialTheme.typography.titleMedium,
            modifier = Modifier.semantics { heading() }
        )
        if (detail != null) {
            Text(
                stringResource(detail),
                style = MaterialTheme.typography.bodyMedium,
                color = MaterialTheme.colorScheme.onSurfaceVariant
            )
        }
    }
}

@Composable
private fun ProgressCard(snapshot: SetupSnapshot) {
    val done = snapshot.doneCount
    val total = snapshot.totalCount
    Card(
        Modifier.fillMaxWidth(),
        shape = RoundedCornerShape(20.dp),
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.primaryContainer)
    ) {
        Column(Modifier.padding(20.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
            Text(
                stringResource(R.string.setup_title),
                style = MaterialTheme.typography.labelMedium,
                color = MaterialTheme.colorScheme.onPrimaryContainer,
                modifier = Modifier.semantics { heading() }
            )
            Text(
                if (snapshot.allDone) stringResource(R.string.setup_all_done)
                else stringResource(R.string.setup_progress, done, total),
                style = MaterialTheme.typography.titleLarge,
                color = MaterialTheme.colorScheme.onPrimaryContainer
            )
            LinearProgressIndicator(
                progress = if (total == 0) 0f else done.toFloat() / total,
                modifier = Modifier.fillMaxWidth().heightIn(min = 8.dp),
                color = MaterialTheme.colorScheme.primary,
                trackColor = MaterialTheme.colorScheme.surface
            )
            if (snapshot.allDone) {
                Text(
                    stringResource(R.string.setup_all_done_detail),
                    style = MaterialTheme.typography.bodyMedium,
                    color = MaterialTheme.colorScheme.onPrimaryContainer
                )
            }
        }
    }
}

@Composable
private fun StepCard(spec: StepSpec, snapshot: SetupSnapshot, actions: HomeActions) {
    val granted = snapshot.isGranted(spec.id)
    val success = MaterialTheme.statusColors.success
    Card(
        Modifier.fillMaxWidth(),
        shape = RoundedCornerShape(20.dp),
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.55f))
    ) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
            Row(verticalAlignment = Alignment.Top, horizontalArrangement = Arrangement.spacedBy(16.dp)) {
                Box(
                    Modifier.size(40.dp).clip(CircleShape)
                        .background(if (granted) MaterialTheme.colorScheme.surface else MaterialTheme.colorScheme.secondaryContainer),
                    contentAlignment = Alignment.Center
                ) {
                    Icon(
                        painterResource(if (granted) R.drawable.ic_check else spec.icon),
                        contentDescription = null,
                        tint = if (granted) success else MaterialTheme.colorScheme.onSecondaryContainer,
                        modifier = Modifier.size(24.dp)
                    )
                }
                Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                    val stateText = stringResource(if (granted) R.string.setup_done else R.string.setup_pending)
                    Text(
                        stringResource(spec.title),
                        style = MaterialTheme.typography.titleMedium
                    )
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
                        Text(
                            stringResource(spec.level.label),
                            style = MaterialTheme.typography.labelMedium,
                            color = MaterialTheme.colorScheme.onSurfaceVariant
                        )
                        Text(
                            stateText,
                            style = MaterialTheme.typography.labelMedium,
                            fontWeight = FontWeight.SemiBold,
                            color = if (granted) success else MaterialTheme.colorScheme.primary
                        )
                    }
                }
            }
            Text(
                stringResource(if (granted && spec.id == SetupId.BATTERY) R.string.perm_battery_done
                    else if (granted && spec.id == SetupId.USB_DEBUGGING) R.string.perm_usb_done
                    else spec.why),
                style = MaterialTheme.typography.bodyMedium,
                color = MaterialTheme.colorScheme.onSurfaceVariant
            )
            StepExtras(spec, snapshot, granted, actions)
        }
    }
}

@Composable
private fun StepExtras(spec: StepSpec, snapshot: SetupSnapshot, granted: Boolean, actions: HomeActions) {
    val permanentlyDenied = spec.id in snapshot.permanentlyDenied
    if (!granted && spec.id == SetupId.NOTIFICATION_ACCESS && Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
        Text(
            stringResource(R.string.perm_listener_restricted),
            style = MaterialTheme.typography.bodyMedium,
            color = MaterialTheme.colorScheme.onSurfaceVariant
        )
    }
    if (!granted && spec.id == SetupId.USB_DEBUGGING && !snapshot.developerOptionsEnabled) {
        Text(
            stringResource(R.string.perm_usb_hint_hidden),
            style = MaterialTheme.typography.bodyMedium,
            color = MaterialTheme.colorScheme.onSurfaceVariant
        )
    }
    if (permanentlyDenied && !granted) {
        Text(
            stringResource(R.string.error_permission_denied_permanent),
            style = MaterialTheme.typography.bodyMedium,
            color = MaterialTheme.colorScheme.error
        )
    }
    FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
        if (granted) {
            // Only steps that live in a system screen offer a way back to it.
            if (spec.opensSystem) {
                OutlinedButton(
                    onClick = { actions.onSetupAction(spec.id) },
                    modifier = Modifier.heightIn(min = 48.dp)
                ) { Text(stringResource(R.string.action_review)) }
            }
        } else if (permanentlyDenied) {
            Button(onClick = actions.onOpenAppInfo, modifier = Modifier.heightIn(min = 48.dp)) {
                Text(stringResource(R.string.action_open_app_info))
            }
        } else {
            Button(
                onClick = { actions.onSetupAction(spec.id) },
                modifier = Modifier.heightIn(min = 48.dp)
            ) {
                if (spec.opensSystem) {
                    Icon(painterResource(R.drawable.ic_open_in_new), contentDescription = null, modifier = Modifier.size(18.dp))
                    Spacer(Modifier.size(8.dp))
                }
                Text(stringResource(spec.actionLabel))
            }
            if (spec.id == SetupId.NOTIFICATION_ACCESS && Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                OutlinedButton(onClick = actions.onOpenAppInfo, modifier = Modifier.heightIn(min = 48.dp)) {
                    Text(stringResource(R.string.action_open_app_info))
                }
            }
            if (spec.id == SetupId.USB_DEBUGGING && !snapshot.developerOptionsEnabled) {
                OutlinedButton(onClick = actions.onAboutPhone, modifier = Modifier.heightIn(min = 48.dp)) {
                    Text(stringResource(R.string.perm_usb_about))
                }
            }
        }
    }
}

// ---------------------------------------------------------------- xiaomi

@Composable
private fun XiaomiCard(actions: HomeActions) {
    Card(
        Modifier.fillMaxWidth(),
        shape = RoundedCornerShape(20.dp),
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.tertiaryContainer)
    ) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
            Text(
                stringResource(R.string.xiaomi_title),
                style = MaterialTheme.typography.titleMedium,
                color = MaterialTheme.colorScheme.onTertiaryContainer,
                modifier = Modifier.semantics { heading() }
            )
            Text(
                stringResource(R.string.xiaomi_why),
                style = MaterialTheme.typography.bodyMedium,
                color = MaterialTheme.colorScheme.onTertiaryContainer
            )
            listOf(R.string.xiaomi_step_autostart, R.string.xiaomi_step_battery, R.string.xiaomi_step_usb).forEachIndexed { i, step ->
                Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                    Text(
                        "${i + 1}.",
                        style = MaterialTheme.typography.bodyMedium,
                        fontWeight = FontWeight.SemiBold,
                        color = MaterialTheme.colorScheme.onTertiaryContainer
                    )
                    Text(
                        stringResource(step),
                        style = MaterialTheme.typography.bodyMedium,
                        color = MaterialTheme.colorScheme.onTertiaryContainer,
                        modifier = Modifier.weight(1f)
                    )
                }
            }
            FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                XiaomiButton(R.string.xiaomi_btn_autostart) { actions.onXiaomi(XiaomiScreen.AUTOSTART) }
                XiaomiButton(R.string.xiaomi_btn_battery) { actions.onXiaomi(XiaomiScreen.BATTERY) }
                XiaomiButton(R.string.xiaomi_btn_permissions) { actions.onXiaomi(XiaomiScreen.PERMISSIONS) }
                XiaomiButton(R.string.xiaomi_btn_developer) { actions.onXiaomi(XiaomiScreen.DEVELOPER) }
            }
        }
    }
}

@Composable
private fun XiaomiButton(@StringRes label: Int, onClick: () -> Unit) {
    OutlinedButton(
        onClick = onClick,
        modifier = Modifier.heightIn(min = 48.dp),
        colors = ButtonDefaults.outlinedButtonColors(contentColor = MaterialTheme.colorScheme.onTertiaryContainer)
    ) { Text(stringResource(label)) }
}

// ---------------------------------------------------------------- about

private fun LazyListScope.aboutSection(version: String, contract: Int, actions: HomeActions) {
    item(key = "about") {
        Card(
            Modifier.fillMaxWidth(),
            shape = RoundedCornerShape(20.dp),
            colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.55f))
        ) {
            Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
                Text(
                    stringResource(R.string.about_title),
                    style = MaterialTheme.typography.titleMedium,
                    modifier = Modifier.semantics { heading() }
                )
                Text(
                    stringResource(R.string.about_version, version) + "  |  " + stringResource(R.string.about_contract, contract),
                    style = MaterialTheme.typography.labelLarge
                )
                Text(
                    stringResource(R.string.about_privacy),
                    style = MaterialTheme.typography.bodyMedium,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
                FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    OutlinedButton(onClick = actions.onOpenNotificationSettings, modifier = Modifier.heightIn(min = 48.dp)) {
                        Text(stringResource(R.string.about_notification_settings))
                    }
                    OutlinedButton(onClick = actions.onOpenAppInfo, modifier = Modifier.heightIn(min = 48.dp)) {
                        Text(stringResource(R.string.about_app_info))
                    }
                    actions.onSendTestNotification?.let { send ->
                        TextButton(onClick = send, modifier = Modifier.heightIn(min = 48.dp)) {
                            Text(stringResource(R.string.about_test_notification))
                        }
                    }
                }
            }
        }
    }
}
