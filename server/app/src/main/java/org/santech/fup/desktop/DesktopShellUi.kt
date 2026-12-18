package org.santech.fup.desktop

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.net.ConnectivityManager
import android.net.NetworkCapabilities
import android.os.BatteryManager
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsHoveredAsState
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.grid.items
import androidx.compose.foundation.hoverable
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.delay
import org.santech.fup.R
import java.text.DateFormat
import java.util.Date

private val StatusBarHeight = 28.dp
private val TaskbarHeight = 56.dp

private data class ShellColors(
    val bar: Color, val text: Color, val panel: Color, val hover: Color, val accent: Color,
    val wallpaper: Brush,
)

@Composable
private fun shellColors(): ShellColors =
    if (isSystemInDarkTheme()) ShellColors(
        bar = Color(0xD9161A22), text = Color(0xFFF1F3F7), panel = Color(0xF21E232D),
        hover = Color(0x26FFFFFF), accent = Color(0xFF6EA8FF),
        wallpaper = Brush.linearGradient(listOf(Color(0xFF0F1420), Color(0xFF1B2A44), Color(0xFF2B1F44))),
    ) else ShellColors(
        bar = Color(0xD9F4F6FA), text = Color(0xFF14181F), panel = Color(0xF2FFFFFF),
        hover = Color(0x1A000000), accent = Color(0xFF2F6FE0),
        wallpaper = Brush.linearGradient(listOf(Color(0xFFCFE0FA), Color(0xFFE6D9F5), Color(0xFFF7E3D6))),
    )

@Composable
fun DesktopShellScreen(
    apps: List<DesktopApp>,
    pinned: List<String>,
    running: List<DesktopApp>,
    onLaunch: (DesktopApp) -> Unit,
    onWindowAction: (DesktopApp, String) -> Unit,
    onTogglePin: (DesktopApp) -> Unit,
    onHome: () -> Unit,
) {
    val c = shellColors()
    var startOpen by remember { mutableStateOf(false) }
    MaterialTheme(colorScheme = if (isSystemInDarkTheme()) darkColorScheme() else lightColorScheme()) {
        Box(
            Modifier.fillMaxSize().background(c.wallpaper)
        ) {
            // Normally the display has no decorations (insets are zero); if it does, keep clear.
            Column(Modifier.fillMaxSize().windowInsetsPadding(WindowInsets.systemBars)) {
                StatusBar(c)
                Spacer(Modifier.weight(1f))
                Taskbar(
                    c, apps, pinned, running, startOpen,
                    onStart = { startOpen = !startOpen },
                    onHome = { startOpen = false; onHome() },
                    onLaunch = { startOpen = false; onLaunch(it) },
                    onWindowAction = onWindowAction,
                )
            }
            if (startOpen) {
                // Scrim above the wallpaper, below the taskbar: a tap outside the panel closes it.
                Box(
                    Modifier.fillMaxSize().windowInsetsPadding(WindowInsets.systemBars)
                        .padding(bottom = TaskbarHeight)
                        .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null) { startOpen = false }
                )
                StartPanel(
                    c, apps, pinned,
                    modifier = Modifier.align(Alignment.BottomStart)
                        .windowInsetsPadding(WindowInsets.systemBars).padding(start = 8.dp, bottom = TaskbarHeight + 8.dp),
                    onLaunch = { startOpen = false; onLaunch(it) },
                    onTogglePin = onTogglePin,
                )
            }
        }
    }
}

@Composable
private fun StatusBar(c: ShellColors) {
    val context = LocalContext.current
    var now by remember { mutableStateOf(Date()) }
    LaunchedEffect(Unit) { while (true) { now = Date(); delay(10_000) } }
    val battery = rememberBattery(context)
    val net = rememberConnectivity(context)
    Row(
        Modifier.fillMaxWidth().height(StatusBarHeight).background(c.bar).padding(horizontal = 12.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(
            DateFormat.getTimeInstance(DateFormat.SHORT).format(now) + "   " +
                DateFormat.getDateInstance(DateFormat.MEDIUM).format(now),
            color = c.text, fontSize = 12.sp,
        )
        Spacer(Modifier.weight(1f))
        Text(net + "   " + battery, color = c.text, fontSize = 12.sp)
    }
}

@Composable
private fun rememberBattery(context: Context): String {
    var text by remember { mutableStateOf("") }
    DisposableEffect(context) {
        val receiver = object : BroadcastReceiver() {
            override fun onReceive(ctx: Context, intent: Intent) {
                val level = intent.getIntExtra(BatteryManager.EXTRA_LEVEL, -1)
                val scale = intent.getIntExtra(BatteryManager.EXTRA_SCALE, 100)
                val charging = intent.getIntExtra(BatteryManager.EXTRA_STATUS, 0) ==
                    BatteryManager.BATTERY_STATUS_CHARGING
                if (level >= 0) text = (level * 100 / scale).toString() + "%" + if (charging) " +" else ""
            }
        }
        val sticky = context.registerReceiver(receiver, IntentFilter(Intent.ACTION_BATTERY_CHANGED))
        sticky?.let { receiver.onReceive(context, it) }
        onDispose { context.unregisterReceiver(receiver) }
    }
    return text
}

@Composable
private fun rememberConnectivity(context: Context): String {
    var text by remember { mutableStateOf("") }
    val offline = stringResource(R.string.desktop_offline)
    LaunchedEffect(Unit) {
        val cm = context.getSystemService(ConnectivityManager::class.java)
        while (true) {
            // A denied permission must not crash the shell: show an unknown state instead.
            val denied = try { cm.getNetworkCapabilities(cm.activeNetwork); false } catch (e: SecurityException) { true }
            val caps = if (denied) null else cm.getNetworkCapabilities(cm.activeNetwork)
            text = when {
                denied -> "?"
                caps == null -> offline
                caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) -> "Wi-Fi"
                caps.hasTransport(NetworkCapabilities.TRANSPORT_CELLULAR) -> "Mobile"
                caps.hasTransport(NetworkCapabilities.TRANSPORT_ETHERNET) -> "Ethernet"
                else -> "Online"
            }
            delay(5_000)
        }
    }
    return text
}

@Composable
private fun Taskbar(
    c: ShellColors, apps: List<DesktopApp>, pinned: List<String>, running: List<DesktopApp>,
    startOpen: Boolean, onStart: () -> Unit, onHome: () -> Unit, onLaunch: (DesktopApp) -> Unit,
    onWindowAction: (DesktopApp, String) -> Unit,
) {
    val byKey = remember(apps) { apps.associateBy { it.key } }
    val pinnedApps = pinned.mapNotNull { byKey[it] }
    Row(
        Modifier.fillMaxWidth().height(TaskbarHeight).background(c.bar).padding(horizontal = 8.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        BarButton(c, selected = startOpen, onClick = onStart, description = stringResource(R.string.desktop_start)) {
            Canvas(Modifier.size(24.dp)) {
                val cell = size.width / 2.4f
                for (i in 0..1) for (j in 0..1)
                    drawRoundRect(
                        SolidColor(c.accent), Offset(i * (cell + size.width * 0.2f), j * (cell + size.width * 0.2f)),
                        Size(cell, cell), CornerRadius(3f),
                    )
            }
        }
        BarButton(c, selected = false, onClick = onHome, description = stringResource(R.string.desktop_home)) {
            Text("⌂", color = c.text, fontSize = 22.sp)
        }
        Box(Modifier.width(1.dp).height(28.dp).background(c.hover))
        pinnedApps.forEach { AppButton(c, it, running.any { r -> r.key == it.key }, onLaunch, onWindowAction) }
        val others = running.filter { r -> pinnedApps.none { it.key == r.key } }
        if (others.isNotEmpty()) Box(Modifier.width(1.dp).height(28.dp).background(c.hover))
        others.forEach { AppButton(c, it, true, onLaunch, onWindowAction) }
    }
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun AppButton(
    c: ShellColors, app: DesktopApp, running: Boolean, onLaunch: (DesktopApp) -> Unit,
    onWindowAction: (DesktopApp, String) -> Unit,
) {
    val context = LocalContext.current
    val icon = remember(app.key) { DesktopApps.icon(context, app, 96) }
    var menu by remember { mutableStateOf(false) }
    val source = remember { MutableInteractionSource() }
    val hovered by source.collectIsHoveredAsState()
    Box {
        Box(
            Modifier.size(44.dp).clip(RoundedCornerShape(8.dp))
                .background(if (hovered || running) c.hover else Color.Transparent)
                .hoverable(source)
                // Tap opens or raises the app; long press (right click) opens its window controls.
                .combinedClickable(onClick = { onLaunch(app) }, onLongClick = { if (running) menu = true }),
            contentAlignment = Alignment.Center,
        ) {
            if (icon != null) Image(icon, app.label, Modifier.size(32.dp))
        }
        DropdownMenu(expanded = menu, onDismissRequest = { menu = false }) {
            val items = listOf(
                "left" to R.string.win_left, "right" to R.string.win_right, "max" to R.string.win_max,
                "center" to R.string.win_center, "move_left" to R.string.win_move_left,
                "move_right" to R.string.win_move_right, "move_up" to R.string.win_move_up,
                "move_down" to R.string.win_move_down, "close" to R.string.win_close,
            )
            items.forEach { (action, label) ->
                DropdownMenuItem(
                    text = { Text(stringResource(label)) },
                    // Moves keep the menu open so a window can be nudged several times.
                    onClick = { if (!action.startsWith("move_")) menu = false; onWindowAction(app, action) },
                )
            }
        }
    }
}

@Composable
private fun BarButton(
    c: ShellColors, selected: Boolean, onClick: () -> Unit, description: String,
    content: @Composable () -> Unit,
) {
    val source = remember { MutableInteractionSource() }
    val hovered by source.collectIsHoveredAsState()
    Box(
        Modifier.size(44.dp).clip(RoundedCornerShape(8.dp))
            .background(if (hovered || selected) c.hover else Color.Transparent)
            .hoverable(source)
            .clickable(onClick = onClick),
        contentAlignment = Alignment.Center,
    ) { content() }
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun StartPanel(
    c: ShellColors, apps: List<DesktopApp>, pinned: List<String>, modifier: Modifier,
    onLaunch: (DesktopApp) -> Unit, onTogglePin: (DesktopApp) -> Unit,
) {
    var query by remember { mutableStateOf("") }
    val shown = remember(apps, query) {
        if (query.isBlank()) apps else apps.filter { it.label.contains(query.trim(), ignoreCase = true) }
    }
    Column(
        modifier.widthIn(max = 560.dp).fillMaxHeight().heightIn(max = 640.dp).clip(RoundedCornerShape(16.dp))
            .background(c.panel).padding(16.dp)
            // Taps inside the panel must not reach the scrim.
            .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null) { },
        verticalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Box(
            Modifier.fillMaxWidth().height(40.dp).clip(RoundedCornerShape(20.dp))
                .background(c.hover).padding(horizontal = 16.dp),
            contentAlignment = Alignment.CenterStart,
        ) {
            if (query.isEmpty())
                Text(stringResource(R.string.desktop_search), color = c.text.copy(alpha = 0.6f), fontSize = 14.sp)
            BasicTextField(
                query, { query = it }, singleLine = true,
                textStyle = androidx.compose.ui.text.TextStyle(color = c.text, fontSize = 14.sp),
                cursorBrush = SolidColor(c.accent), modifier = Modifier.fillMaxWidth(),
            )
        }
        Text(stringResource(R.string.desktop_all_apps), color = c.text.copy(alpha = 0.7f), fontSize = 12.sp)
        LazyVerticalGrid(
            GridCells.Fixed(5), Modifier.weight(1f),
            horizontalArrangement = Arrangement.spacedBy(8.dp), verticalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            items(shown, key = { it.key }) { app ->
                val context = LocalContext.current
                val icon = remember(app.key) { DesktopApps.icon(context, app, 128) }
                val source = remember { MutableInteractionSource() }
                val hovered by source.collectIsHoveredAsState()
                Column(
                    Modifier.clip(RoundedCornerShape(12.dp))
                        .background(if (hovered) c.hover else Color.Transparent)
                        .hoverable(source)
                        // Long press pins or unpins; a plain click launches.
                        .combinedClickable(onClick = { onLaunch(app) }, onLongClick = { onTogglePin(app) })
                        .padding(vertical = 8.dp),
                    horizontalAlignment = Alignment.CenterHorizontally,
                ) {
                    if (icon != null) Image(icon, app.label, Modifier.size(56.dp))
                    else Spacer(Modifier.size(56.dp))
                    Text(
                        app.label, color = c.text, fontSize = 11.sp, maxLines = 1,
                        overflow = TextOverflow.Ellipsis, modifier = Modifier.padding(top = 4.dp, start = 2.dp, end = 2.dp),
                    )
                }
            }
        }
    }
}
