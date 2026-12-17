# Design: notification popups, call popups, pairing status

Status: **implemented** in FUP 1.1.0 (desktop). The design below is kept as written; the section "Implementation status" at the end lists what was built and where the code differs from it. Wire format: [api-contract.md](api-contract.md) (v2). Decisions: [decisions_contract_v2.md](decisions_contract_v2.md) (steps 9 and 12). Qt 5.15 Widgets, macOS first.
Sizes are Qt logical px (HiDPI scaling is done by Qt). Anything marked "(verify)" was not tested on hardware.

Contract gap to settle with `lucia`: v2 `/notification` has only `MSG` (no separate title). The card therefore shows app name as header and `MSG` as body. If a `title` field is added later, render it bold above the body; the layout below already has the slot (hidden when empty).

## 1. Notification popup

### 1.1 When to use what

| Situation | Output |
|-----------|--------|
| Device PAIRED, WebSocket up, popups enabled, not paused | Popup card (this section) |
| WebSocket down at arrival, device LEGACY/UNPAIRED, v1 payload | `QSystemTrayIcon::showMessage(appName, MSG, icon)` as today |
| User chose "System notification" style, or "Pause popups" is on | Tray message (paused: nothing, see 1.9) |
| Windows: `SHQueryUserNotificationState` not `QUNS_ACCEPTS_NOTIFICATIONS` (full screen, presentation, busy) | Tray message, the OS applies its own Do Not Disturb |
| Session locked, no screen available | Tray message |
| `ongoing` is true, `isGroupSummary` is true, or empty `MSG` and no actions | Nothing |

macOS limitation: `QSystemTrayIcon::showMessage` goes through the system notification center and Qt 5.15 cannot attach buttons or a reply field to it, and the per-notification icon is likely replaced by the FUP app icon (verify). Native actionable notifications (`UNNotificationCategory`, `UNTextInputNotificationAction`) would need Objective-C++ plus a signed bundle; not in scope, possible later as `notification_native_mac.mm`. Qt cannot read macOS Focus / Do Not Disturb (no public API), so on macOS the popup does not honor it: that is why the in-app "Pause notification popups" toggle exists. Windows can be detected (above). On Linux there is no portable check, same toggle. Popups also may not appear over full-screen apps on macOS (verify `Qt::WA_MacAlwaysShowToolWindow`).

### 1.2 Window and placement

- One frameless top-level window per card: `Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint`, `WA_ShowWithoutActivating`, `WA_TranslucentBackground`, `WA_MacAlwaysShowToolWindow`. Not shown in taskbar/Dock/Cmd-Tab.
- Screen: the screen of the main window if visible, otherwise `QGuiApplication::primaryScreen()`; fixed while the stack is non-empty. Use `availableGeometry()` (excludes menu bar, Dock, taskbar). Re-layout on `QScreen::availableGeometryChanged`, `screenAdded`, `screenRemoved`.
- Corner (config `ui/popupCorner`: `auto|topRight|bottomRight|topLeft|bottomLeft`): auto = top-right on macOS and Linux, bottom-right on Windows. Margin 12 px from the edges (8 px below the menu bar). Stack grows away from the corner edge. Gap between cards 8 px.
- Max 4 visible cards. Others wait in a FIFO queue (max 20, oldest dropped). A small chip "+N more" (24 px high) sits after the last card while the queue is not empty. While the queue is not empty visible cards auto-hide after at most 4 s (hover still pauses).
- Calls use their own panel (section 2) pinned at the corner, outside the 4-card count.

### 1.3 Card layout (360 x auto, min 88, radius 10, padding 12)

```
+--------------------------------------------------+
| [icon 40]  Chat                              [x] |  header: app name 11pt, secondary color
|            Alice: are you there? I am outside    |  body: plain text, max 4 lines, elided
|            the door, can you open it when ...    |
|            [ Reply ] [ Mark as read ] [ ... ]    |  <= 3 buttons + overflow
+--------------------------------------------------+
```

- Icon 40x40 from the launcher icon cache by `PKGID`, fallback `:/imgs/phone.png`. Rounded 8 px.
- Header: app name (elide right), close button 28x28 hit area, 12 px glyph, tooltip `notif.dismiss`.
- Body: custom `ElidedTextLabel` (QTextLayout, word wrap, last line elided with "...", 4 lines max). Input is plain text: `Qt::PlainText`, strip control chars (keep `\n`), cut to 1000 chars before layout, `setLayoutDirection(Qt::LayoutDirectionAuto)`. Never interpret HTML or links.
- Buttons: 28 px high, min 72 wide, label elided in the middle, default platform style (follows dark mode). All with `Qt::NoFocusPolicy` so a click never makes the window active; exception is the reply field (1.4).
- More than 3 actions (contract max 5): first 3 inline plus a 28x28 "..." button (`notif.more`) opening a `QMenu` with the rest.
- No actions: no button row (card is 64 px high min).
- Colors only from `QPalette`: fill `Window` (dark: lightened 106%), border `Mid` 1 px, text `WindowText`, secondary `PlaceholderText`. No hard-coded grays.

### 1.4 Reply

Clicking an action with `hasReply` replaces the button row with an inline row (+40 px, 120 ms ease-out, none when reduced motion):

```
|            [ Type a reply...            ] [>]    |  QLineEdit 28 px + send button 28x28
```

- Field takes focus (`Qt::ClickFocus`; the click activates the window, expected because the user chose to type). Max length 4096, any Unicode, IME safe (use `returnPressed`, not key events, so composition Enter is not stolen).
- Enter sends if the trimmed text is not empty (otherwise ignored). Esc: first press closes the reply row and returns the buttons; the text is kept for 30 s if reopened. Single line only (no Shift+Enter).
- Sending: field and button disabled, placeholder `notif.reply.sending`; `result.ok` shows `notif.reply.sent` for 1.2 s then the card closes; on error the row re-enables, text is preserved, an error line (1.7) appears.
- Timeout: 5 s with no `result` (contract).

### 1.5 Dismiss

The (x) sends `dismiss {key}` and hides the card at once (optimistic). `not_dismissable`, `not_found` are ignored silently; other errors are only logged (the user already got rid of the popup). With the WebSocket down the (x) closes the popup only (tooltip `notif.dismiss.offline`). Auto-hide never sends `dismiss`: the notification stays on the phone.

### 1.6 Auto-hide, hover, update in place

| Case | Time |
|------|------|
| No actions | 6 s |
| With actions | 10 s |
| With reply action | 15 s |
| Queue not empty | min(remaining, 4 s) |

- Timer pauses while the mouse is over the card, while the card has keyboard focus, and while the reply field is non-empty. After the pause ends at least 2 s remain. Fade out 120 ms.
- Same `deviceId/key` arrives again: update that card in place (no new card, no new position). Replace body/icon/actions; skip entirely if `MSG` and actions are unchanged. Restart the timer. A 150 ms background pulse (skipped under reduced motion). An open reply row and its text are preserved.
- `removed` for a visible key: close with fade, unless a reply is in progress or text is typed: then keep the card, disable the buttons and show `notif.removed` as secondary line.
- `isGroupSummary` and empty posts never reach the stack (also filtered in `NotificationHelper`).

### 1.7 Disabled and error states

```
WebSocket down while visible:
|            [ Reply ] [ Mark as read ]  (greyed)  |  tooltip on each: notif.offline.tooltip
Error after an action:
|            ! This notification is already gone.  |  line in 12 px, WindowText + "!" icon, 6 s
```

Buttons re-enable on reconnect. Errors map `result.error` to strings in section 4 (`notif.err.*`); unknown values use `notif.err.generic` with the code.

### 1.8 Keyboard, focus, accessibility

- Never call `activateWindow()` or `QWidget::setFocus()` on show. A new card must not steal keystrokes from the app the user is typing in (`WA_ShowWithoutActivating`; verify on macOS where `Qt::Tool` maps to a panel).
- Tray menu item "Show notifications" (`ui.show_notifications`) brings the stack forward and gives the first card focus. Inside a focused card: Tab/Shift+Tab cycle buttons (buttons get `Qt::TabFocus` only while the card is active), Space/Enter activates, Esc closes the card (same as auto-hide, no `dismiss`), Delete sends `dismiss`.
- Each card: `setAccessibleName("<app>: <text>")`, buttons named by label, close button `notif.dismiss`, and a `QAccessible::Alert` event on show. Targets are at least 28 px; text at least 12 px.
- Reduced motion (config `ui/reducedMotion = auto|on|off`; auto reads macOS `accessibilityDisplayShouldReduceMotion`, Windows `SPI_GETCLIENTAREAANIMATION`, Linux: off): no slide, no pulse, no height animation; fades become instant show/hide.
- Motion otherwise: enter = fade 0 to 1 plus 16 px slide from the screen edge, 160 ms OutCubic; stack re-flow 120 ms.

### 1.9 Pause

Tray checkable action `ui.popups.pause`. While on: no popups and no tray messages for notifications (they remain on the phone); calls still show (a missed call is worth knowing) unless the user also disabled calls in settings. The tray icon uses `:/imgs/notif_warn.png`-style state as hint (reuse, see 3.3).

## 2. Call popup

One `CallPopup` per device, a single window pinned at the stack corner above notification cards. Width 360. Driven only by `call_state`; commands carry `callId`.

### 2.1 States

| Event | Panel |
|-------|-------|
| `ringing`, incoming | Ringing panel (stays until state changes; no auto-hide) |
| `offhook` (from ringing, or outgoing) | Ongoing panel with timer |
| `idle` after `offhook` | "Call ended - mm:ss" 3 s then close |
| `idle` after `ringing` without our answer/reject | Missed call card, 10 s, then goes to the normal stack as a plain notification entry |
| `idle` after `ringing` where the user pressed Reject | Close at once |
| WebSocket drops during a call | Panel stays, buttons disabled (`call.offline.tooltip`), timer keeps counting; after reconnect the snapshot decides (no snapshot = idle) |

Ringing:

```
+--------------------------------------------------+
| [ (o) ]  Incoming call                  on Pixel 7|  caption, device name if >1 device
|          Alice                                    |  name 15pt bold; number 12pt below if name
|          +1 555 123 4567                          |  number alone if no name
|    [  Reject  ]              [  Answer  ]         |  2 buttons 36 px, 150 wide
+--------------------------------------------------+
```

Ongoing:

```
+--------------------------------------------------+
| [ (o) ]  Call in progress  03:12                  |
|          Alice                                    |
|    [ Hang up ]   [ ) Listen (experimental) ]      |  Listen = checkable, only if setting on
+--------------------------------------------------+
```

- Avatar 40 px: circle with the first letter of the name, else a phone glyph. Number label forced `Qt::LeftToRight`.
- Reject uses the red fill, Answer the green fill, Hang up red: white text, 1 px border, always with text and glyph (never color alone). Fills `#2E7D32` / `#C62828` in both themes (contrast with white roughly 5:1, verify); the only fixed colors, wrapped in `popup_style::semantic(Role)`. Everything else from `QPalette`.
- Number hidden: name and number both empty gives `call.unknown`; if `READ_CALL_LOG` is missing (capability `number=false`) append a "Why?" link that opens the permission prompt (2.3). The word "hidden" is used only when the number is empty and `capabilities.calls.number` is true (`call.hidden`).
- Timer counts locally from the first `offhook` timestamp.
- Keyboard: when the panel has focus Enter = default button (Answer on ringing, Hang up on ongoing), Esc does nothing (a call is never dismissed by accident). It is shown without stealing focus, like cards.
- Outgoing call: no ringing panel, straight to ongoing ("Outgoing call").

### 2.2 Listen (experimental)

Visible only when `calls/listenExperimental` is on (Settings, off by default) and state is `offhook`. Label always includes "(experimental)". First use per run shows `call.listen.confirm` (OK / Cancel). On: `Device::startCallListen()` starts scrcpy `--no-video --no-control --audio-source=voice-call-downlink`; the button shows pressed state and the caption line reads `call.listen.on`. The user cannot talk (stated in the tooltip). If scrcpy exits within 3 s, or the process ends with an error, the toggle goes off and `call.listen.fail` shows. Stops on `idle`, Hang up, or toggle off. Silent audio cannot be detected, so the tooltip warns it may stay silent on some phones.

### 2.3 Missing permissions

Source: `capabilities.calls` from `/hello` (`state`, `number`, `contacts`, `answer`).

- Missing `state`: no events at all, so no popup; the one-time prompt below is the only signal.
- Missing `answer`: Answer/Reject/Hang up disabled with tooltip `call.perm.answer.tooltip` and a "Fix..." button (`call.perm.fix`) in the panel.
- Missing `number` / `contacts`: panel shows what it has; no extra nagging beyond the prompt.

One-time prompt per device (config `calls/promptShown/<serial>`; "Don't ask again" sets `calls/promptNever/<serial>`; reopenable from the device menu "Call permissions..."). A non-modal dialog attached to the main window, shown when the device first becomes PAIRED with `capabilities.calls` incomplete:

```
+--------------------------------------------------+
| Allow call controls on Pixel 7?                  |
| To see who is calling and to answer from this    |
| computer, FUP needs these Android permissions.   |
| FUP can grant them over USB with:                |
|  adb shell pm grant org.santech.fup \            |
|     android.permission.READ_PHONE_STATE          |
|     android.permission.READ_CALL_LOG             |
|     android.permission.READ_CONTACTS             |
|     android.permission.ANSWER_PHONE_CALLS        |
|   [Don't ask again]  [Not now]  [Grant permissions]|
+--------------------------------------------------+
```

The command list is selectable monospace text so the user can copy it. "Grant permissions" runs the four `pm grant` calls via `Device::grantCallPermissions()`, then re-reads `/hello`. If any fails, show `call.perm.fail` with the adb error text (Android may block restricted permissions on sideloaded apps: unverified, see decisions doc section 3).

### 2.4 Command failures (`result{ok:false}`)

Inline line under the buttons, 6 s, buttons re-enabled, mapping in `call.err.*`: `permission_denied` (also reopens the prompt link), `not_found` (call ended: panel closes after 1 s), `unsupported`, `send_failed`, `rate_limited`, no result in 3 s = `call.err.timeout`.

## 3. Pairing and connection status

### 3.1 State model (desktop side, per device)

`Device::PairingState { Unpaired, Pending, Paired, Legacy }` plus `bool wsConnected`. Derivation: `Legacy` = requests arrive without `X-FUP-Contract` (v1 phone app); `Pending` = token sent, no authenticated request yet or last was 401; `Paired` = last authenticated request OK; `Unpaired` = no token sent (not paired, or user chose Unpair).

### 3.2 Display

| State | Label | Tooltip | Actions |
|-------|-------|---------|---------|
| Paired + WS up | Connected | none | Unpair |
| Paired + WS down | Paired, reconnecting... | `pair.down.tip` | Pair again |
| Pending | Pairing... | `pair.pending.tip` | Pair again |
| Unpaired | Not paired | `pair.unpaired.tip` | Pair this phone |
| Legacy | Old phone app (limited) | `pair.legacy.tip` | none |

Where it appears:

- Tray menu: a disabled first row per connected device `"<device> - <label>"` with the status icon (16 px), then "Show notifications", "Pause notification popups", then the existing items.
- Main window: a status strip (28 px high) under the device combo: icon, label, a "Details" tooltip, and the action button on the right. In Paired+live state it is quiet (secondary text color), in other states text uses `WindowText` plus the icon (not color alone).

```
Tray menu                              Main window strip
+-------------------------------+      +--------------------------------------+
| (o) Pixel 7 - Connected       |      | Device: [Pixel 7           v]        |
| Show notifications            |      | (o) Connected              [Unpair]  |
| [x] Pause notification popups |      +--------------------------------------+
| -----------------------------  |      | (!) Pairing...         [Pair again]  |
| ...existing actions...        |      +--------------------------------------+
+-------------------------------+
```

### 3.3 Icons

Reuse for now (existing in `imgs.qrc`): connected `imgs/status/device.png`, WS down `imgs/status/offline.png`, Unpaired `imgs/status/unauthorized.png`, Legacy `imgs/status/permissions.png`, Pending `imgs/notif_warn.png`, pause hint `imgs/notif_warn.png`, tray `imgs/tray/tray_dark.png` / `tray_light.png` unchanged.

Proposed new assets (single-color SVG, tinted at runtime with `QPalette::WindowText` via `QPainter::CompositionMode_SourceIn`, so they work in dark mode): `imgs/status/pair_ok.svg`, `pair_pending.svg`, `pair_off.svg`, `link_down.svg`, `legacy.svg`, `imgs/popup/close.svg`, `more.svg`, `send.svg`, `imgs/call/answer.svg`, `reject.svg`, `hangup.svg`, `listen.svg`, `missed.svg`, `avatar_phone.svg`. Not created here.

## 4. Strings (English source, neutral Spanish)

Use `tr("English", "id")` (id as disambiguation) so `.ts` files carry the id; Spanish goes to a new `fup_es.ts` (pipeline by `diego`). `%1` positional args, plural via `%n`.

| id | English | Español |
|----|---------|---------|
| notif.dismiss | Dismiss | Descartar |
| notif.dismiss.offline | Closes this popup only. The notification stays on the phone. | Solo cierra este aviso. La notificación sigue en el teléfono. |
| notif.more | More actions | Más acciones |
| notif.reply.placeholder | Type a reply | Escribe una respuesta |
| notif.reply.send | Send | Enviar |
| notif.reply.sending | Sending... | Enviando... |
| notif.reply.sent | Sent | Enviado |
| notif.working | Working... | Procesando... |
| notif.offline.tooltip | The phone connection is down. Actions return when it reconnects. | Se perdió la conexión con el teléfono. Las acciones volverán al reconectar. |
| notif.removed | Cleared on the phone | Eliminada en el teléfono |
| notif.queue.more | +%n more | +%n más |
| notif.err.stale | This notification changed. Try again. | Esta notificación cambió. Inténtalo de nuevo. |
| notif.err.not_found | This notification is already gone from the phone. | Esta notificación ya no está en el teléfono. |
| notif.err.no_action | This action is no longer available. | Esta acción ya no está disponible. |
| notif.err.no_reply_input | This action cannot take a reply. | Esta acción no admite respuesta. |
| notif.err.send_failed | Android refused the action. Open it on the phone. | Android rechazó la acción. Ábrela en el teléfono. |
| notif.err.permission_denied | FUP needs notification access on the phone. | FUP necesita acceso a las notificaciones en el teléfono. |
| notif.err.timeout | The phone did not respond. Check the connection. | El teléfono no respondió. Revisa la conexión. |
| notif.err.generic | Could not complete the action (%1). | No se pudo completar la acción (%1). |
| ui.show_notifications | Show notifications | Mostrar notificaciones |
| ui.popups.pause | Pause notification popups | Pausar avisos de notificación |
| ui.style.label | Notification style | Estilo de notificaciones |
| ui.style.popup | Popup with buttons | Aviso con botones |
| ui.style.system | System notification | Notificación del sistema |
| ui.corner.label | Popup position | Posición de los avisos |
| ui.reduced_motion | Reduce motion | Reducir animaciones |
| call.incoming | Incoming call | Llamada entrante |
| call.outgoing | Outgoing call | Llamada saliente |
| call.ongoing | Call in progress | Llamada en curso |
| call.on_device | on %1 | en %1 |
| call.unknown | Unknown caller | Llamante desconocido |
| call.hidden | Hidden number | Número oculto |
| call.why | Why? | ¿Por qué? |
| call.answer | Answer | Contestar |
| call.reject | Reject | Rechazar |
| call.hangup | Hang up | Colgar |
| call.ended | Call ended - %1 | Llamada finalizada - %1 |
| call.missed | Missed call | Llamada perdida |
| call.missed.from | Missed call from %1 | Llamada perdida de %1 |
| call.listen | Listen (experimental) | Escuchar (experimental) |
| call.listen.tooltip | Plays the call audio from the phone on this computer. You can hear the call, but the other person cannot hear you. It may stay silent on some phones. | Reproduce en este equipo el audio de la llamada del teléfono. Puedes oír la llamada, pero la otra persona no te oye. En algunos teléfonos puede quedar en silencio. |
| call.listen.on | Listening. You cannot speak. | Escuchando. No puedes hablar. |
| call.listen.confirm | Only listen when everyone on the call knows. Listening to a call can be restricted by law. | Escucha solo si todos los participantes de la llamada lo saben. Escuchar una llamada puede estar restringido por ley. |
| call.listen.fail | Could not capture call audio on this phone. | No se pudo capturar el audio de la llamada en este teléfono. |
| call.offline.tooltip | The phone connection is down. Call controls return when it reconnects. | Se perdió la conexión con el teléfono. El control de llamadas volverá al reconectar. |
| call.perm.title | Allow call controls on %1? | ¿Permitir el control de llamadas en %1? |
| call.perm.body | To see who is calling and to answer from this computer, FUP needs these Android permissions. FUP can grant them over USB with: | Para ver quién llama y contestar desde este equipo, FUP necesita estos permisos de Android. FUP puede concederlos por USB con: |
| call.perm.grant | Grant permissions | Conceder permisos |
| call.perm.later | Not now | Ahora no |
| call.perm.never | Don't ask again | No volver a preguntar |
| call.perm.menu | Call permissions... | Permisos de llamadas... |
| call.perm.ok | Permissions granted. | Permisos concedidos. |
| call.perm.fail | Android refused: %1. On the phone open Settings > Apps > FUP > Permissions and allow them there. If an option is greyed out, open the app menu and choose Allow restricted settings. | Android lo rechazó: %1. En el teléfono abre Ajustes > Aplicaciones > FUP > Permisos y concédelos allí. Si una opción aparece atenuada, abre el menú de la aplicación y elige Permitir ajustes restringidos. |
| call.perm.answer.tooltip | Answering from the computer needs the Answer calls permission. | Contestar desde el equipo requiere el permiso para responder llamadas. |
| call.perm.fix | Fix... | Arreglar... |
| call.err.permission_denied | Android did not allow this. Grant the call permissions. | Android no lo permitió. Concede los permisos de llamadas. |
| call.err.not_found | The call already ended. | La llamada ya terminó. |
| call.err.unsupported | This Android version cannot do that from the computer. | Esta versión de Android no puede hacerlo desde el equipo. |
| call.err.send_failed | Android refused the request. | Android rechazó la solicitud. |
| call.err.rate_limited | Too many requests. Wait a moment. | Demasiadas solicitudes. Espera un momento. |
| call.err.timeout | The phone did not respond. | El teléfono no respondió. |
| pair.paired | Connected | Conectado |
| pair.down | Paired, reconnecting... | Emparejado, reconectando... |
| pair.pending | Pairing... | Emparejando... |
| pair.unpaired | Not paired | Sin emparejar |
| pair.legacy | Old phone app (limited) | Aplicación del teléfono antigua (limitada) |
| pair.line | %1 - %2 | %1 - %2 |
| pair.down.tip | The phone is paired but the live connection is down. FUP is retrying. | El teléfono está emparejado, pero la conexión en vivo se cayó. FUP está reintentando. |
| pair.pending.tip | Waiting for the phone to confirm. Keep it connected and unlocked. | Esperando que el teléfono confirme. Mantenlo conectado y desbloqueado. |
| pair.unpaired.tip | Notifications from this phone are not shown until it is paired. | Las notificaciones de este teléfono no se muestran hasta emparejarlo. |
| pair.legacy.tip | Update the FUP app on the phone to get notification buttons and call controls. | Actualiza la aplicación FUP en el teléfono para tener botones en las notificaciones y control de llamadas. |
| pair.action.pair | Pair this phone | Emparejar este teléfono |
| pair.action.repair | Pair again | Emparejar de nuevo |
| pair.action.unpair | Unpair | Desemparejar |
| pair.update_app | Update the phone app | Actualiza la aplicación del teléfono |

## 5. Implementation breakdown

New files (snake_case, add to `FUP.pro` and `imgs.qrc`; `valeria` owns them):

| File | Class | Role |
|------|-------|------|
| `app/popup_style.{h,cpp}` | namespace `popup_style` | `isDark(QPalette)`, `semantic(Role)` (green/red), `tintedIcon(path, palette, size)`, `reducedMotion()`, `corner()`, sizes constants |
| `app/elided_text_label.{h,cpp}` | `ElidedTextLabel` | plain text, N lines, elide last line (QTextLayout) |
| `app/notification_popup.{h,cpp}` | `NotificationCard : QWidget`, `NotificationStack : QObject` | card UI/timers; stack = placement, queue, max 4, update by key |
| `app/call_popup.{h,cpp}` | `CallPopup : QWidget` | ringing/offhook/ended/missed, timer, listen toggle |
| `app/call_permission_dialog.{h,cpp}` | `CallPermissionDialog : QDialog` | one-time prompt (2.3) |
| `app/device_status_widget.{h,cpp}` | `DeviceStatusWidget : QWidget` | strip in main window; same text feeds the tray row |
| `app/popup_style_mac.cpp` | | reduced-motion query only on macOS (like `native_launcher_writer_mac.cpp`) |

Existing files touched: `notificationhelper.{h,cpp}` becomes the router (popup vs `tray->showMessage`, section 1.1); `mainwindow.{h,cpp,ui}` for the strip, tray rows and two checkable actions; `config.{h,cpp}` for `ui/popupCorner`, `ui/notificationStyle`, `ui/reducedMotion`, `calls/listenExperimental`, `calls/promptShown/<serial>`, `calls/promptNever/<serial>`.

Signals/slots (names proposed here; align with the desktop contract owner, only the shape matters):

```
Device -> NotificationHelper
  void notificationPosted(const NotificationData&);   // key, pkgId, appName, text, iconPath, postTime, ongoing, QVector<NotifAction{index,title,hasReply}>
  void notificationRemoved(const QString &key);
  void commandResult(const QString &id, bool ok, const QString &error, const QString &detail);
  void linkStateChanged(Device::PairingState, bool wsConnected);
Device -> CallPopup (via NotificationHelper)
  void callStateChanged(const QString &callId, const QString &state, const QString &direction,
                        const QString &number, const QString &displayName, qint64 timestamp);
NotificationHelper/CallPopup -> Device
  QString Device::sendCommand(const QString &type, const QJsonObject &fields); // returns id; result arrives in commandResult; 5 s (3 s calls) timeout handled by Device
  bool Device::startCallListen(); void stopCallListen(); void grantCallPermissions();
  CallCapabilities Device::callCapabilities() const;   // state, number, contacts, answer
NotificationCard -> NotificationStack
  void actionRequested(const QString &key, int index, const QString &reply);
  void dismissRequested(const QString &key);
  void closed(const QString &key);
CallPopup
  void answerRequested(const QString &callId); rejectRequested(...); hangupRequested(...); listenToggled(bool);
```

`NotificationStack` keeps `QHash<QString key, NotificationCard*>` and `QHash<QString cmdId, QString key>` to route results; keys are `deviceId/key` and opaque (never parsed). Cards are parentless top-level widgets owned by the stack (`deleteLater` on close). Theme: handle `QEvent::PaletteChange` / `ApplicationPaletteChange` to re-tint icons and repaint (macOS appearance switch delivering it is expected, verify).

Not verified (no code was built or run): non-activating behavior of `Qt::Tool` windows on macOS and over full-screen apps, `availableGeometry` with Dock/menu bar on multi-monitor, macOS palette change on appearance switch, contrast ratios, whether scrcpy returns call audio, `pm grant` of restricted permissions, wording of the Android restricted-settings path.

## 6. Implementation status

Built in 1.1.0 (files in section 5, all in `app/FUP.pro`): notification cards and stack, call panel, call permission dialog, pairing status strip and tray status rows, "Show notifications" and "Pause notification popups" in the tray menu, "Call permissions..." in the tray menu, and a settings form. Translations: English source strings with ids and a Spanish `app/fup_es.ts`; the UI follows the system language.

What the code does, read from `app/notification_popup.cpp`, `call_popup.cpp`, `call_permission_dialog.cpp`, `device_status_widget.cpp`, `Device.cpp` and `configdialog.cpp` (not run on hardware by this documentation pass):

- Routing (`Device::notificationRoute`): Silent when "Pause notification popups" is on; Tray when the style is "System notification"; Popup only when the device is Paired, the command channel is up and `popup_style::systemIsBusy()` is false (only Windows can say it is busy); otherwise Tray. A notification without `key` always uses the tray.
- Cards: 4 visible, 20 queued, "+N more" chip, auto-hide 6 / 10 / 15 s (4 s when the queue is not empty), pause on hover, focus or typed reply text. Up to 3 inline buttons plus a "..." menu. Reply row with Enter / Send, Esc closes it, text kept 30 s. The (x) sends `dismiss` when the channel is up and only closes the popup otherwise; Esc closes without `dismiss`, Delete or Backspace dismisses.
- Calls: pinned panel outside the 4-card count; Answer / Reject while ringing; Hang up with timer while in call; "Call ended - mm:ss" for 3 s; missed call panel for 10 s and then a plain notification entry; Enter answers or hangs up, Esc does nothing; "Why?" link when the number is missing because `READ_CALL_LOG` is not granted.
- Popup fixes: card heights and the gap between cards are fixed (8 px, `popup_style::kGap`); the Send button is disabled while the reply is empty or whitespace; a repeated notification key always refreshes `postTime` and the actions of the existing card; when a device is removed its popups and call popup are cleared; animations are guarded with `QPointer` (crash fix).
- Settings form (File > Settings, added to `configdialog`): Notification style (Popup with buttons / System notification), Popup position (Automatic, four corners), Reduce motion (Automatic / On / Off), and the checkbox "Listen (experimental)". Stored as `ui/notificationStyle`, `ui/popupCorner`, `ui/reducedMotion`, `calls/listenExperimental`. `calls/enabled` (default true) is read by the call panel but has no UI.

Deviations from the design above:

- **No new SVG assets.** The proposed `imgs/status/*.svg`, `imgs/popup/*.svg` and `imgs/call/*.svg` were not created. The glyphs (close, more, send, answer, reject, hang up, phone) and the avatar are drawn in code in `popup_style.cpp`, tinted with the palette. The status strip reuses the existing PNGs (`imgs/status/device.png`, `offline.png`, `unauthorized.png`, `permissions.png`, `imgs/notif_warn.png`).
- **Reply-row height animation not done.** Opening the reply row (section 1.4) changes the card height at once instead of the 120 ms ease-out. Enter, dismiss and re-flow animations (fade, slide, move) do exist and honor the reduced-motion setting.
- **Call timer.** The in-call timer starts when the desktop first sees an `offhook` (or an outgoing call in progress) event, not when the call really connected on the phone, so it can run a few seconds behind. After a WebSocket drop the panel keeps counting; the reconnect snapshot decides, and no snapshot within 3 s closes it.
- **"Fix..." button.** It is shown next to the call buttons while ringing or in call when the phone reports no `answer` capability or a command returned `permission_denied`. It opens the same `CallPermissionDialog` as the "Why?" link and the tray entry. It does not grant anything by itself, and the dialog is shown on its own only once per device (`calls/promptShown/<serial>`, or never with `calls/promptNever/<serial>`).
- **Permission dialog.** After the four `pm grant` commands succeed, the dialog sends the `connect` broadcast so the phone registers its call monitor and reports its capabilities. On any failure it shows the Android restricted-settings hint and the manual path.
- **Pairing state derivation (section 3.1).** The code does not use "last authenticated request OK / 401". `Device::pairingState` returns Paired when the sticky flag `pairing/<serial>/v2` is set (set by any valid-token request or WebSocket `hello`, kept across restarts), else Legacy when a request without `X-FUP-Contract` and without token arrived after the `pair` broadcast (so the "Old phone app (limited)" label is reachable), else Pending when a `pair` broadcast was sent (also for v2 requests with no valid token yet), else Unpaired (read from code, not run). "Unpair" sends the `unpair` broadcast first, then resets the desktop-side token and flag, closes the WebSocket and sets the in-memory flag `unpairedByUser` (no automatic re-pair until "Pair again" or an adb reconnect).
- **Settings form added.** The design only listed config keys; a form was added to the existing settings dialog. There is no setting for `calls/enabled` or `pairing/authMode`.
- **Native platform notifications** (section 1.1, `notification_native_mac.mm`) were not built; macOS Focus / Do Not Disturb is still not read.

Still not verified (no hardware run): non-activating behavior of `Qt::Tool` windows on macOS and over full-screen apps, `availableGeometry` with Dock/menu bar on multi-monitor, palette change on appearance switch, contrast ratios, whether scrcpy returns call audio, `pm grant` of restricted permissions on a real phone.
