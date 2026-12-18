@file:OptIn(ExperimentalMaterial3Api::class, ExperimentalLayoutApi::class)

package org.santech.fup.ui

import android.os.Build
import android.text.format.DateUtils
import androidx.annotation.DrawableRes
import androidx.annotation.StringRes
import androidx.compose.foundation.Image
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.graphics.drawscope.scale
import androidx.compose.ui.graphics.drawscope.translate
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.shadow
import androidx.compose.foundation.clickable
import androidx.compose.foundation.Canvas
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.draw.drawBehind
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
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
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.setValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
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
import org.santech.fup.Transport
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
    val onOnboardingBack: () -> Unit,
    val onOnboardingNext: () -> Unit,
    val onOnboardingSkip: () -> Unit,
    val onReopenOnboarding: () -> Unit,
    val onOnboardingComplete: () -> Unit,
    /** Null when test notifications are not available (release builds). */
    val onSendTestNotification: (() -> Unit)?,
)

private val ScreenPadding = 16.dp
private val CardGap = 12.dp
private val MaxContentWidth = 640.dp

@Composable
fun HomeScreen(
    snapshot: SetupSnapshot,
    onboardingCompleted: Boolean,
    onboardingPageIndex: Int,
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
            if (onboardingCompleted) TopAppBar(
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
        if (onboardingCompleted) {
            MainScreen(
                snapshot = snapshot,
                appVersion = appVersion,
                contractVersion = contractVersion,
                actions = actions,
                modifier = Modifier.fillMaxSize().padding(padding)
            )
        } else {
            OnboardingBackdrop(Modifier.fillMaxSize()) {
                OnboardingScreen(
                    snapshot = snapshot,
                    pageIndex = onboardingPageIndex,
                    actions = actions,
                    modifier = Modifier.fillMaxSize().padding(padding).align(Alignment.TopCenter)
                )
            }
        }
    }
}

@Composable
private fun MainScreen(
    snapshot: SetupSnapshot,
    appVersion: String,
    contractVersion: Int,
    actions: HomeActions,
    modifier: Modifier = Modifier,
) {
    Box(modifier, contentAlignment = Alignment.TopCenter) {
        LazyColumn(
            Modifier.widthIn(max = MaxContentWidth).fillMaxSize(),
            contentPadding = PaddingValues(horizontal = ScreenPadding, vertical = ScreenPadding),
            verticalArrangement = Arrangement.spacedBy(CardGap)
        ) {
            statusSection(snapshot, actions)
            attentionSection(snapshot, actions)
            aboutSection(appVersion, contractVersion, actions)
        }
    }
}

@Composable
private fun OnboardingBackdrop(modifier: Modifier, content: @Composable BoxScope.() -> Unit) {
    val dark = isSystemInDarkTheme()
    val base = if (dark) Color(0xFF0B1B2E) else Color(0xFFF4F7FB)
    val blob = if (dark) Color(0xFF3E6AA8) else Color(0xFF7F9BBE)
    Box(
        modifier.background(base).drawBehind {
            drawRect(Brush.radialGradient(
                listOf(blob.copy(alpha = 0.55f), Color.Transparent),
                center = Offset(0f, size.height * 0.12f), radius = size.width * 0.95f))
            drawRect(Brush.radialGradient(
                listOf(blob.copy(alpha = 0.38f), Color.Transparent),
                center = Offset(size.width, size.height), radius = size.width * 0.9f))
        },
        content = content
    )
}

@Composable
private fun OnboardingScreen(
    snapshot: SetupSnapshot,
    pageIndex: Int,
    actions: HomeActions,
    modifier: Modifier = Modifier,
) {
    val pages = snapshot.pages
    if (pages.isEmpty()) {
        Box(modifier, contentAlignment = Alignment.Center) {
            Button(onClick = actions.onOnboardingComplete) { Text(stringResource(R.string.onboarding_finish)) }
        }
        return
    }
    val currentIndex = pageIndex.coerceIn(0, pages.lastIndex)
    val page = pages[currentIndex]
    val spec = AllSetupSteps.firstOrNull { it.id == page.ids.firstOrNull() }
    val granted = spec != null && snapshot.isGranted(spec.id)
    val deniedForGood = spec != null && spec.id in snapshot.permanentlyDenied && !granted

    Column(
        modifier.widthIn(max = 560.dp).padding(horizontal = 24.dp, vertical = 12.dp),
        horizontalAlignment = Alignment.CenterHorizontally
    ) {
        // Segmented progress.
        Row(Modifier.fillMaxWidth().padding(top = 4.dp), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            pages.forEachIndexed { i, _ ->
                Box(
                    Modifier.weight(1f).height(4.dp).clip(CircleShape).background(
                        if (i <= currentIndex) MaterialTheme.colorScheme.primary
                        else MaterialTheme.colorScheme.onSurface.copy(alpha = 0.12f)
                    )
                )
            }
        }
        Text(
            stringResource(R.string.onboarding_page_count, currentIndex + 1, pages.size),
            style = MaterialTheme.typography.labelMedium,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
            modifier = Modifier.padding(top = 10.dp)
        )

        Column(
            Modifier.weight(1f).fillMaxWidth().verticalScroll(rememberScrollState()),
            horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.Center
        ) {
            Card(
                Modifier.fillMaxWidth(),
                shape = RoundedCornerShape(32.dp),
                colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surface.copy(alpha = 0.74f)),
                border = BorderStroke(1.dp, Color.White.copy(alpha = 0.55f)),
                elevation = CardDefaults.cardElevation(defaultElevation = 0.dp)
            ) {
                Column(
                    Modifier.fillMaxWidth().padding(horizontal = 24.dp, vertical = 32.dp),
                    horizontalAlignment = Alignment.CenterHorizontally,
                    verticalArrangement = Arrangement.spacedBy(16.dp)
                ) {
                    AppleOnboardingHero(page)
                    if (spec != null) {
                        PermissionState(spec, granted)
                        PermissionHints(spec, snapshot, granted, deniedForGood)
                    } else if (page == OnboardingPage.XIAOMI) {
                        XiaomiCard(actions)
                    }
                }
            }
        }

        // One action at a time: allow it, or continue once it is done.
        val needsAction = spec != null && !granted
        val blocked = needsAction && !page.skippable
        val primaryLabel = when {
            page == OnboardingPage.DONE -> R.string.onboarding_finish
            needsAction && deniedForGood -> R.string.action_open_app_info
            needsAction -> spec!!.actionLabel
            else -> R.string.onboarding_continue
        }
        // Back, the main action and Skip share one row.
        Row(
            Modifier.fillMaxWidth().padding(bottom = 8.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            if (currentIndex > 0) PillButton(R.string.onboarding_back, actions.onOnboardingBack, primary = false, compact = true)
            PillButton(
                label = primaryLabel,
                onClick = {
                    when {
                        page == OnboardingPage.DONE -> actions.onOnboardingComplete()
                        needsAction && deniedForGood -> actions.onOpenAppInfo()
                        needsAction -> actions.onSetupAction(spec!!.id)
                        else -> actions.onOnboardingNext()
                    }
                },
                modifier = Modifier.weight(1f)
            )
            if (page.skippable && needsAction || page == OnboardingPage.XIAOMI) {
                PillButton(R.string.onboarding_skip, actions.onOnboardingSkip, primary = false, compact = true)
            }
        }
    }
}

/** Full-width gradient pill for the main action; tonal pill for Back and Skip. */
@Composable
private fun PillButton(
    @StringRes label: Int,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    primary: Boolean = true,
    compact: Boolean = false,
    enabled: Boolean = true,
) {
    val accent = MaterialTheme.colorScheme.primary
    val bg = if (primary) Modifier.background(
        Brush.horizontalGradient(listOf(accent, accent.copy(red = accent.red * 0.8f, green = minOf(1f, accent.green * 1.15f))))
    ) else Modifier.background(MaterialTheme.colorScheme.onSurface.copy(alpha = 0.08f))
    Box(
        modifier
            .heightIn(min = 56.dp)
            .then(if (primary && enabled) Modifier.shadow(10.dp, CircleShape, ambientColor = accent, spotColor = accent) else Modifier)
            .clip(CircleShape)
            .then(bg)
            .alpha(if (enabled) 1f else 0.45f)
            .clickable(enabled = enabled, role = Role.Button, onClick = onClick)
            .padding(horizontal = if (compact) 22.dp else 28.dp),
        contentAlignment = Alignment.Center
    ) {
        Text(
            stringResource(label),
            style = if (compact) MaterialTheme.typography.labelLarge else MaterialTheme.typography.titleMedium,
            fontWeight = FontWeight.SemiBold,
            color = if (primary) Color.White else MaterialTheme.colorScheme.onSurface
        )
    }
}

@Composable
private fun PermissionState(spec: StepSpec, granted: Boolean) {
    val ok = MaterialTheme.statusColors.success
    val color = if (granted) ok else MaterialTheme.colorScheme.onSurfaceVariant
    Row(
        Modifier.clip(CircleShape).background(color.copy(alpha = 0.14f)).padding(horizontal = 14.dp, vertical = 7.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(6.dp)
    ) {
        if (granted) Icon(painterResource(R.drawable.ic_check), null, tint = ok, modifier = Modifier.size(16.dp))
        Text(
            if (granted) stringResource(R.string.setup_done)
            else stringResource(spec.level.label),
            style = MaterialTheme.typography.labelLarge,
            color = color,
            fontWeight = FontWeight.SemiBold
        )
    }
}

@Composable
private fun PermissionHints(spec: StepSpec, snapshot: SetupSnapshot, granted: Boolean, deniedForGood: Boolean) {
    @Composable
    fun hint(@StringRes text: Int, error: Boolean = false) = Text(
        stringResource(text),
        style = MaterialTheme.typography.bodyMedium,
        color = if (error) MaterialTheme.colorScheme.error else MaterialTheme.colorScheme.onSurfaceVariant,
        textAlign = TextAlign.Center
    )
    if (!granted && spec.id == SetupId.NOTIFICATION_ACCESS && Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU)
        hint(R.string.perm_listener_restricted)
    if (!granted && spec.id == SetupId.USB_DEBUGGING && !snapshot.developerOptionsEnabled)
        hint(R.string.perm_usb_hint_hidden)
    if (deniedForGood) hint(R.string.error_permission_denied_permanent, error = true)
}

@Composable
private fun AppleOnboardingHero(page: OnboardingPage) {
    val spec = AllSetupSteps.firstOrNull { it.id == page.ids.firstOrNull() }
    val title = when (page) {
        OnboardingPage.WELCOME -> R.string.onboarding_welcome_title
        OnboardingPage.DONE -> R.string.onboarding_done_title
        OnboardingPage.XIAOMI -> R.string.xiaomi_title
        else -> spec?.title ?: R.string.setup_title
    }
    val detail = when (page) {
        OnboardingPage.WELCOME -> R.string.onb_short_welcome
        OnboardingPage.DONE -> R.string.onb_short_done
        OnboardingPage.XIAOMI -> R.string.onb_short_xiaomi
        else -> when (spec?.id) {
            SetupId.NOTIFICATION_ACCESS -> R.string.onb_short_listener
            SetupId.POST_NOTIFICATIONS -> R.string.onb_short_post
            SetupId.PHONE_STATE -> R.string.onb_short_call_state
            SetupId.ANSWER_CALLS -> R.string.onb_short_answer
            SetupId.CALL_LOG -> R.string.onb_short_call_log
            SetupId.CONTACTS -> R.string.onb_short_contacts
            SetupId.BATTERY -> R.string.onb_short_battery
            SetupId.USB_DEBUGGING -> R.string.onb_short_usb
            else -> R.string.setup_title
        }
    }
    PageArt(page, spec?.icon ?: R.drawable.ic_settings)
    Text(
        stringResource(title),
        style = MaterialTheme.typography.headlineMedium,
        fontWeight = FontWeight.Bold,
        textAlign = TextAlign.Center,
        modifier = Modifier.semantics { heading() }
    )
    Text(
        stringResource(detail),
        style = MaterialTheme.typography.bodyLarge,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
        textAlign = TextAlign.Center
    )
}

/** Per-page illustration (res/drawable/ill_ob_*.xml). */
@Composable
private fun PageArt(page: OnboardingPage, mainIcon: Int) {
    val art = when (page) {
        OnboardingPage.WELCOME -> R.drawable.ill_ob_welcome
        OnboardingPage.LISTENER -> R.drawable.ill_ob_listener
        OnboardingPage.POST_NOTIFICATIONS -> R.drawable.ill_ob_post
        OnboardingPage.CALL_STATE -> R.drawable.ill_ob_callstate
        OnboardingPage.CALL_ANSWER -> R.drawable.ill_ob_callanswer
        OnboardingPage.CALL_LOG -> R.drawable.ill_ob_calllog
        OnboardingPage.CONTACTS -> R.drawable.ill_ob_contacts
        OnboardingPage.BATTERY -> R.drawable.ill_ob_battery
        OnboardingPage.USB -> R.drawable.ill_ob_usb
        OnboardingPage.XIAOMI -> R.drawable.ill_ob_tools
        OnboardingPage.DONE -> R.drawable.ill_ob_done
    }
    Image(
        painter = painterResource(art),
        contentDescription = null,
        modifier = Modifier.fillMaxWidth().height(180.dp)
    )
}

@Composable
private fun WelcomeOrDoneFeature(page: OnboardingPage) {
    val items = if (page == OnboardingPage.DONE) listOf(
        R.drawable.ic_check_circle to R.string.onboarding_feature_ready,
        R.drawable.ic_notifications to R.string.onboarding_feature_notifications,
        R.drawable.ic_phone_android to R.string.onboarding_feature_devices
    ) else listOf(
        R.drawable.ic_notifications to R.string.onboarding_feature_notifications,
        R.drawable.ic_call to R.string.onboarding_feature_calls,
        R.drawable.ic_phone_android to R.string.onboarding_feature_devices
    )
    Column(Modifier.fillMaxWidth().padding(top = 4.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
        items.forEach { (icon, label) ->
            Row(
                Modifier.fillMaxWidth().clip(RoundedCornerShape(18.dp))
                    .background(MaterialTheme.colorScheme.surface.copy(alpha = 0.8f))
                    .padding(horizontal = 14.dp, vertical = 12.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(12.dp)
            ) {
                Icon(painterResource(icon), null, tint = MaterialTheme.colorScheme.primary, modifier = Modifier.size(22.dp))
                Text(stringResource(label), style = MaterialTheme.typography.bodyLarge, fontWeight = FontWeight.Medium)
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
            var wifiOpen by remember { mutableStateOf(false) }
            val wifiName = if (Transport.isWifi) Transport.desktopName().orEmpty() else null
            if (wifiName != null) {
                Text(
                    stringResource(R.string.wifi_connected_to, wifiName.ifEmpty { Transport.host() }),
                    style = MaterialTheme.typography.bodyMedium,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
            }
            OutlinedButton(
                onClick = { wifiOpen = true },
                modifier = Modifier.heightIn(min = 48.dp)
            ) { Text(stringResource(R.string.wifi_connect)) }
            if (wifiOpen) WifiPairDialog(onDismiss = { wifiOpen = false })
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
        R.drawable.ic_usb, Level.RECOMMENDED, R.string.perm_usb_open, true),
)
private val AllSetupSteps = BasicSteps + CallSteps + ReliabilitySteps + ConnectionSteps

private fun LazyListScope.attentionSection(snapshot: SetupSnapshot, actions: HomeActions) {
    val missing = AllSetupSteps.filter { it.id.applicable && !snapshot.isGranted(it.id) }
    if (missing.isEmpty()) return
    item(key = "attention") {
        Card(
            Modifier.fillMaxWidth(),
            shape = RoundedCornerShape(24.dp),
            colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.62f))
        ) {
            Column(Modifier.padding(20.dp), verticalArrangement = Arrangement.spacedBy(16.dp)) {
                Text(
                    stringResource(R.string.setup_attention_title),
                    style = MaterialTheme.typography.titleMedium,
                    modifier = Modifier.semantics { heading() }
                )
                missing.forEachIndexed { index, spec ->
                    if (index > 0) Spacer(Modifier.size(4.dp))
                    AttentionSetupRow(spec, snapshot, actions)
                }
            }
        }
    }
}

@Composable
private fun AttentionSetupRow(spec: StepSpec, snapshot: SetupSnapshot, actions: HomeActions) {
    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            Icon(
                painterResource(spec.icon),
                contentDescription = null,
                tint = MaterialTheme.colorScheme.primary,
                modifier = Modifier.size(24.dp)
            )
            Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(2.dp)) {
                Text(stringResource(spec.title), style = MaterialTheme.typography.titleSmall)
                Text(stringResource(spec.level.label), style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
            }
        }
        Text(stringResource(spec.why), style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
        StepExtras(spec, snapshot, granted = false, actions = actions)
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
                    OutlinedButton(onClick = actions.onReopenOnboarding, modifier = Modifier.heightIn(min = 48.dp)) {
                        Text(stringResource(R.string.setup_review))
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
