# FUP Architecture

## Overview

FUP (FakeYourPhone) is a cross-platform phone-mirroring application inspired by Apple's Continuity. A Qt/C++ tray application on the desktop and a Kotlin companion APK on Android mirror the phone's notifications to the desktop and open phone apps as desktop windows through scrcpy virtual displays.

Status of the protocol: contract v1 and contract v2 (pairing token, notification actions and inline reply, WebSocket command channel, call events and commands) are both implemented in FUP 1.1.0. See [api-contract.md](api-contract.md) and [decisions_contract_v2.md](decisions_contract_v2.md). The UI design behind the popups is in [design_notifications_calls.md](design_notifications_calls.md). Items that only exist in code and were not run on a real phone are called out in those documents.

## Big picture

```
┌────────────────────────────── Desktop (Qt 5.15 / C++17) ──────────────────────────────┐
│  Application (single instance, fup:// handler)      MainWindow (tray menu + app grid)  │
│  HttpServer 127.0.0.1:44333  <----------------+     DevicesManager (adb devices poll) │
│  WsCommandServer 127.0.0.1:44334 <------------+     Device (one per phone)             │
│  NotificationHelper -> NotificationStack/Card |       - adb commands (QProcess)        │
│  CallPopup, CallPermissionDialog, status strip|       - one scrcpy process per app     │
│  NativeLauncherWriter (mac, linux, win)       |       - pairing token, command channel │
└───────────────────────────────────────────────┼───────────────┬────────────────────────┘
                 HTTP POST (JSON / base64 PNG)  |               | adb (USB or TCP)
                 WebSocket (commands, calls)    |               |  - adb reverse (44333, 44334)
                 through "adb reverse"          |               |  - adb shell am broadcast
                                                |               |  - adb logcat
                                                |               |  - scrcpy --new-display
┌───────────────────────────────────────────────┴───────────────┴────────────────────────┐
│  Android companion (Kotlin, package org.santech.fup, minSdk 24)                         │
│  MainActivity (Compose)   NotificationService (listener)   BroadcastReceiver (DUMP)     │
│  FeedBack (Retrofit, one worker)   MsgHelper (icons, launchers, notification JSON)      │
│  Pairing, Handshake, CommandSocket, CommandDispatcher, CallMonitor, CallControl          │
└──────────────────────────────────────────────────────────────────────────────────────────┘
```

Three channels:

- Phone to desktop, HTTP over `adb reverse`: the phone calls `http://localhost:44333/`, which adb forwards to the desktop server. Notifications, launchers, icons, `/hello`.
- Phone and desktop, WebSocket over `adb reverse` (`ws://127.0.0.1:44334/v2/ws`): desktop commands (notification action and reply, dismiss, call answer, reject, hang up), their results, and call events. The phone opens it once it is paired.
- Desktop to phone, `adb shell am broadcast` to the companion's receiver: the bootstrap channel (`pair`, `unpair`, `connect` and the v1 actions).

The screen itself is not part of either channel: scrcpy talks to the phone through adb on its own.

## System components

### Desktop application (Qt/C++)

| Component | File | Purpose |
|-----------|------|---------|
| main | `app/main.cpp` | Entry point. Starts the server; if port 44333 is busy it shows a warning and keeps running without notifications |
| Application | `app/application.{h,cpp}` | Single-instance app (QSingleApp). A second launch sends `show` (or the `fup://` URL from its arguments) to the primary instance and exits with 0; `handleLaunchMessage` accepts only those two. On macOS it receives `fup://launch?device=<serial>&pkg=<package>` as a `QFileOpenEvent` and emits `launchRequested` |
| MainWindow | `app/mainwindow.{h,cpp,ui}` | Tray icon and menu, device selector, app launcher grid, launch logic (`launchApp`, `handleLaunchRequest`), tray messages |
| HttpServer | `app/server.{h,cpp}` | HTTP/1.1 server on `127.0.0.1:44333` for the phone's POST requests, with token check, per-endpoint limits and a connection cap |
| DevicesManager | `app/devicesmanager.{h,cpp}` | Polls `adb devices`, tracks state (device, offline, unauthorized), creates `Device` objects |
| Device | `app/Device.{h,cpp}` | One Android device: `adb reverse` (both ports), broadcast commands, logcat reader, scrcpy processes, pairing state, `sendCommand` for the WebSocket, call listen |
| AppAdder | `app/AppAdder.{h,cpp}` | Launcher list parsing and icon bookkeeping |
| WsCommandServer | `app/ws_command_server.{h,cpp}` | `QWebSocketServer` on `127.0.0.1:44334`, path `/v2/ws`. `hello` with token within 5 s, one live socket per device, pings, command ids and result timeouts, close codes |
| PairingAuth | `app/pairing_auth.{h,cpp}` | Token generation (256 bits, base64url), constant-time compare, sliding-window failure limiter (10 failures per 60 s) |
| NotificationHelper | `app/notificationhelper.{h,cpp}` | Parses notification payloads (identity by `key`, updates, summaries, ongoing) and routes each one: popup, tray message or silent |
| NotificationStack, NotificationCard | `app/notification_popup.{h,cpp}` | The popup cards: placement in a corner, queue, inline actions and reply, auto-hide, dismiss |
| notification_skin | `app/notification_skin.{h,cpp}` | Looks of the popup card (macOS, Windows, GNOME, KDE, Android, FUP) as data; see [notification_skins.md](notification_skins.md) |
| CallPopup | `app/call_popup.{h,cpp}` | Pinned panel for ringing, in-call, ended and missed calls; answer, reject, hang up, listen toggle |
| CallPermissionDialog | `app/call_permission_dialog.{h,cpp}` | One-time prompt and tray entry to grant the four call permissions with `pm grant` |
| DeviceStatusWidget | `app/device_status_widget.{h,cpp}` | Pairing/connection strip under the device combo and the text of the tray status row |
| popup_style | `app/popup_style.{h,cpp}`, `app/popup_style_mac.cpp` | Shared look: sizes, palette-based colors, glyphs drawn in code, corner and reduced-motion settings |
| ElidedTextLabel | `app/elided_text_label.{h,cpp}` | Plain-text label that wraps and elides the last line |
| VirtualDisplayWatcher | `app/virtual_display_watcher.{h,cpp}` | Polls the phone to close an app window when the app leaves its virtual display |
| NativeLauncherWriter | `app/native_launcher_writer.{h,cpp}`, `native_launcher_format.{h,cpp}`, `native_launcher_writer_{mac,linux,win}.cpp` | Creates and removes OS-native launchers that open `fup://` links. macOS writer verified; Linux (`.desktop`) and Windows (`.lnk`) writers exist and are not verified |
| Config | `app/config.{h,cpp}` | Settings in `~/.config/org.santech.FUP` (QSettings, INI, owner-only permissions): tool paths, pairing tokens and flags, `ui/*` and `calls/*` settings. Finds `adb` and `scrcpy` on `PATH` and in `/opt/homebrew/bin`, `/usr/local/bin`, `/usr/bin` |
| Defs | `app/Defs.{h,cpp}` | Constants (package id, URL scheme, ports 44333 and 44334, local paths; the per-device cache is under `QStandardPaths::CacheLocation`) |
| QSingleApp, QAutostart | `app/QSingleApp/`, `app/QAutostart/` | Single-instance and autostart libraries |

### Android application (Kotlin)

| Component | File | Purpose |
|-----------|------|---------|
| MainActivity | `server/.../MainActivity.kt` | Compose UI: "not paired" banner, status and shortcut to the notification-access settings |
| NotificationService | `server/.../NotificationService.kt` | `NotificationListenerService`: receives every phone notification; on connect it starts the handshake |
| BroadcastReceiver | `server/.../BroadcastReceiver.kt` | Commands from the desktop (v1 `fup:` actions, `pair`, `unpair`, `connect`). Protected by `android.permission.DUMP`, so only the adb shell can call it |
| FeedBack | `server/.../FeedBack.kt` | Retrofit client to `http://localhost:44333/`, the interceptor that adds `X-FUP-Token` and `X-FUP-Contract`, and the single worker thread (`FeedBack.io`) that keeps order |
| MsgHelper | `server/.../MsgHelper.kt` | Builds notification JSON (v2 fields and actions), renders icons to PNG, queries launcher apps |
| Pairing | `server/.../Pairing.kt` | Token storage and `PairState` (UNPAIRED, PENDING, PAIRED, LEGACY) |
| Handshake | `server/.../Handshake.kt` | `POST /hello` with capabilities and backoff retry |
| Backoff | `server/.../Backoff.kt` | Single scheduler thread and delay steps |
| CommandSocket | `server/.../CommandSocket.kt` | OkHttp WebSocket client: `hello` with token, reconnect with backoff, result replies |
| CommandDispatcher | `server/.../CommandDispatcher.kt` | Routes `notification_action`, `notification_open`, `dismiss` and `call_*` commands |
| NotificationActions, ActiveNotifications | `server/.../NotificationActions.kt`, `ActiveNotifications.kt` | Describe a notification's buttons and fire them (with `RemoteInput` for replies); access to the live listener service |
| CallMonitor, CallTracker, CallControl | `server/.../CallMonitor.kt`, `CallTracker.kt`, `CallControl.kt` | Telephony state, number and contact name, the call state machine, answer/reject/hang up through `TelecomManager` |
| Defs | `server/.../Defs.kt` | Constants (action names, contract version, default WebSocket port) |

Build variants: `src/debug` adds `DebugTools` and `TestActionReceiver` (a QA test notification with "Mark read" and inline "Reply"); `src/release` has a stub `DebugTools` without them.

## Data flows

### Device connection

```
DevicesManager polls "adb devices" -> new device in state "device"
  -> Device::connectDevice
       adb -s <serial> reverse tcp:44333 tcp:44333
       adb -s <serial> reverse tcp:44334 tcp:44334      (WebSocket command channel)
       adb -s <serial> logcat -s org.santech.fup        (read, never trusted; no events come from it)
       broadcast  pair (token, --ei contract 2)         (every connect)
       broadcast  start service     (rebind the notification listener)
       broadcast  get launchers
       pm grant org.santech.fup android.permission.POST_NOTIFICATIONS
       open the companion app
```

`adb reverse` rules are lost when the device disconnects or adb restarts, so they are created on every connect. A device in `unauthorized` state is only logged until the user accepts the USB debugging prompt on the phone.

### Pairing and the command channel

```
Desktop: broadcast pair (token)  -> BroadcastReceiver -> Pairing.setToken -> Handshake
Phone:   POST /hello (X-FUP-Token, capabilities)  -> desktop answers {contract, paired, wsPort}
Phone:   PairState becomes PAIRED -> CommandSocket opens ws://127.0.0.1:44334/v2/ws
Phone:   {"type":"hello","deviceId","token"}  -> desktop checks token -> {"type":"hello_ack","ok":true}
Phone:   sends the current call_state when a call is active
```

The first authenticated request sets a sticky flag on the desktop, which closes the migration window for that device. If the WebSocket drops, the phone reconnects with backoff (1, 2, 5, 10, 30 s) and the desktop disables the popup buttons meanwhile; it can wake the app with a `connect` broadcast. On a `401` (or a close `4401`) the desktop re-sends `pair` and the phone re-runs `/hello`. Hello retries on the phone use the backoff 5, 10, 20, 40, 60 s (60 s repeating); unforced hellos (resume) are at least 5 s apart; a WebSocket close `4401` or `4404` schedules exactly one hello through the backoff. A `/hello` answered with `paired:false` leaves the phone in PENDING (token stored) or UNPAIRED, without WebSocket.

The desktop derives the pairing state in `Device::pairingState`: Paired when the sticky v2 flag is set; Legacy when a request without `X-FUP-Contract` and without token arrived after the `pair` broadcast; Pending when `pair` was sent (also for requests with `X-FUP-Contract` >= 2 and no valid token); otherwise Unpaired.

"Unpair" in the desktop UI sends the `unpair` broadcast first (the phone clears its token, closes the socket and cancels its hello retries), then sets the in-memory flag `unpairedByUser`, so the desktop does not re-pair on its own. Pair again, or an adb reconnect (`connectDevice`), clears the flag.

Details and error codes are in [api-contract.md](api-contract.md).

### Launcher list and icons (icons over HTTP)

```
Desktop: broadcast get_launchers
  -> BroadcastReceiver (goAsync) -> FeedBack.io worker
       1. POST /launchers        JSON array {LAUNCHER_PKG, LAUNCHER_ACTY, LAUNCHER_LABEL}
       2. POST /launcher-icon    one request per app: headers pkgId + originalSize, body = base64 PNG
  -> HttpServer -> Device::processLaunchers / saveIcon
       icon stored under <CacheLocation>/org.santech.fup/<serial>/icons/<pkg>   (macOS: ~/Library/Caches/FUP; `FUP_CACHE_DIR` replaces the root for QA)
       204 No Content when the same bytes are already cached
```

Icons travel over the same HTTP channel as everything else. Nothing is pulled from the phone's private storage (the earlier approach used `adb shell run-as`, which only works on debuggable builds, and it is gone). Ordering is guaranteed because the list is sent first and the icons follow on the same worker.

### Notification pipeline

```
Android notification posted
  -> NotificationService -> MsgHelper.printNotif   (returns at once)
  -> FeedBack.io worker (single thread, FIFO)
       dropped unless PairState is PAIRED or LEGACY; group summaries and empty posts are dropped
       1. icon for the app            POST /launcher-icon   (skipped if already uploaded)
       2. small icon of the notification, when it has one   POST /launcher-icon
       3. the notification            POST /notification    JSON array [{status, NID, MSG, PKGID, PKGNAME, ..., key, postTime, ongoing, actions}]
  -> HttpServer (token check) -> Device::parseNotif -> NotificationHelper::parse
       identity deviceId/key, update in place, summaries and ongoing ignored
       Device::notificationRoute decides:
         Popup   paired + command channel up + style "popup" + not paused + system not busy
         Tray    tray->showMessage(app name, text, icon)   (system style, not paired, channel down, no key)
         Silent  "Pause notification popups" is on
  -> NotificationStack / NotificationCard (popup)
       buttons -> Device::notificationAction -> WebSocket notification_action -> phone fires the PendingIntent
       reply   -> same, with the text in `reply` (RemoteInput)
       (x)     -> Device::dismissNotification -> WebSocket dismiss -> cancelNotification
       "removed" from the phone closes the card
       click on the card / native banner / tray message
                -> MainWindow::openAppFromNotification: opens the phone app in its scrcpy window, then
                   Device::openNotification -> WebSocket notification_open{key, displayId}
                   -> phone fires Notification.contentIntent on the virtual display of that app
                   (display id from the scrcpy line "New display: ... (id=N)"; 0 when mirroring the main screen)
```

The single worker is what makes "icons before the notification" an actual guarantee. A command that gets no `result` in 5 seconds is reported as failed in the card.

### Calls

```
Phone: CallMonitor (READ_PHONE_STATE) -> CallTracker (dedupe, callId) -> CommandSocket call_state
Desktop: WsCommandServer -> Device::handleCallState -> callStateChanged -> CallPopup
  ringing:  Reject / Answer      -> call_reject / call_answer  -> TelecomManager
  offhook:  Hang up, timer       -> call_hangup
  idle:     "Call ended" for 3 s; a missed call becomes a plain notification after 10 s
  optional: Listen (experimental) -> scrcpy --no-video --no-control --no-window --audio-source=voice-call-downlink
```

The four runtime permissions are granted from the desktop with `pm grant` (`CallPermissionDialog`); afterwards a `connect` broadcast makes the app register its call monitor and report its capabilities.

### Opening a phone app as a window (scrcpy)

```
User clicks an app in the grid (or opens a fup:// link)
  -> MainWindow::launchApp
       window already running? raise it
       otherwise Device::runScrcpy
          scrcpy -s <serial> --no-cleanup
                 --new-display=<size>/<dpi/2>   virtual display, one per window
                 --start-app=+<package> -x      start (force-stop first) the app on that display
                 --no-vd-system-decorations     only the app, no status or navigation bar
                 --no-audio  --window-title=<label>
```

- The desktop uses the official scrcpy (5.1 on the development machine) from `PATH`, not a fork.
- One scrcpy process per app, in a `QMap<QString, QProcess*>` keyed by package id.
- On Unix the process starts through a per-app symlink to scrcpy, so each window is a separate process with its own name (the macOS process name shown in the Dock).
- A scrcpy that exits with an error within 15 seconds is reported to the user with its last output.
- In coherence mode (default) `VirtualDisplayWatcher` polls `cmd activity stack list` on the phone about every 1.5 s; when the app has left its virtual display (two consecutive empty polls) the window and its scrcpy process are closed (this is the only way the window closes when the app leaves the virtual display; the desktop does not read events from logcat). Back is right click or MOD+b in the scrcpy window.

### Native launchers

```
Tray menu "Crear lanzadores nativos"
  -> NativeLauncherWriter (macOS shown) writes ~/Applications/FUP/<App>.app per phone app
       Contents/MacOS/launch      sh script: exec /usr/bin/open 'fup://launch?device=<serial>&pkg=<package>'
       Contents/Resources/icon.icns   built from the phone icon with sips + iconutil
       Contents/Resources/fup_launcher.txt   marker (device + package), used by removal
User opens the launcher (Launchpad, Spotlight)
  -> macOS opens fup://launch?... -> FUP.app (scheme registered by app/info_mac.plist)
  -> Application::parseLaunchUrl -> MainWindow::handleLaunchRequest -> launchApp
```

- Nothing is written until the user picks the menu entry. The folder is in the user's home, never `/Applications`.
- Removal only deletes bundles that carry the marker for that device.
- When two apps (or two devices) would get the same name, the macOS and Windows writers pick "Label", then "Label (pkg)", then "Label (pkg - device)" and never replace the bundle of another device. On Linux the file name already contains the device id and a file of another device is never replaced.
- If FUP was not running, the request waits up to 20 seconds for the phone's launcher list to arrive.
- Linux writes `fup-*.desktop` files in `~/.local/share/applications` plus a `fup-url-handler.desktop` for the `x-scheme-handler/fup` scheme; Windows writes `.lnk` files in a "FUP" folder of the Start menu. Both write paths exist in code and were **not verified** on those systems.

## Communication protocol

### Phone to desktop: HTTP

- Server: `QTcpServer` bound to `127.0.0.1`, port 44333 (`Defs::serverPort`).
- Endpoints (all POST, header `deviceId` required): `/hello`, `/notification`, `/launchers`, `/launcher-icon`, `/notifStatus`. Details in [api-contract.md](api-contract.md).
- The Android network security config allows cleartext only to `localhost` and `127.0.0.1`.
- Limits: headers 64 KiB; body 1 MB for icons, 512 KB for notifications and launchers, 16 KB for the rest; 10 s for an incomplete request; at most 16 connections (`503` beyond); `Host` header must be local; any `Origin` header gets `403`; one response per connection.
- Every request carries `X-FUP-Token`; the desktop answers `401`/`429` as described in the contract. The default `authMode=warn` still accepts a device that never authenticated.

### Phone and desktop: WebSocket

- `ws://127.0.0.1:44334/v2/ws`, one live socket per device, JSON text frames up to 64 KiB, first message `hello` with the token. Close codes `4400`, `4401`, `4404`, `4409`, `4413`.
- Desktop to phone: `notification_action`, `notification_open`, `dismiss`, `call_answer`, `call_reject`, `call_hangup`, each answered by `result`. Phone to desktop: `call_state`.

### Desktop to phone: adb

- `adb -s <serial> shell am broadcast -a android.intent.action.VIEW -n org.santech.fup/org.santech.fup.BroadcastReceiver --es action <X> --es deviceId <serial>`
- Actions: start service, stop service, get launchers, get package info, launch activity, notification status, request notification access (all `fup:` prefixed) and the v2 `pair`, `unpair`, `connect`.
- Every value goes through shell quoting on the desktop; the receiver validates package ids and activity names before starting anything.

## Platform-specific notes

### macOS
- USB monitoring: IOKit.
- Bundle `FUP.app` with Info.plist from `app/info_mac.plist` (registers `fup://`).
- Native launchers are supported.
- The Dock click event is turned into "show window".

### Windows
- USB monitoring: WMI. Native launchers: `.lnk` writer present, not verified. The popup router also asks `SHQueryUserNotificationState` and falls back to tray messages when the system is busy.

### Linux
- USB monitoring: udev. Native launchers: `.desktop` writer present, not verified.

(Only the macOS path was exercised; Windows and Linux were not run. macOS can be packaged with `tools/package_macos.sh`, see [build-guide.md](build-guide.md).)

## Security considerations

- The HTTP and WebSocket servers bind to loopback only and reject non-local `Host` headers and any `Origin` header. They are reachable from the phone only through `adb reverse`.
- Every phone request carries a per-device 256-bit token delivered by the DUMP-protected `pair` broadcast; the desktop compares it in constant time and rate-limits failures. The token is stored in the user-only config file and in the app's private storage, and is never logged.
- The receiver on the phone requires `android.permission.DUMP` (held by the adb shell), so other apps cannot send commands.
- `allowBackup` is off and the backup rules exclude everything.
- Package ids, device ids and file names that come from the phone are validated before they reach a path, a shell command or an OS launcher.
- ADB needs USB debugging authorization from the user; notification access needs explicit user permission.
- No cloud services. With the default `authMode=warn`, a device that has never authenticated can still be impersonated by another app on the phone or a process on the desktop until the first authenticated request sets the sticky flag; `enforce` closes that (set `pairing/authMode` in the config file). A process of the same desktop user can read the config file and so the token.

## Companion never takes the phone's screen

On connect/resume the desktop only sends broadcasts to `BroadcastReceiver` (`fup:start_service`, `fup:get_launchers`, pairing).
That starts the companion's process in the background, even after a force stop; the `MainActivity` is no longer launched,
so the phone's user is not interrupted. Opening the app screen stays a manual action on the phone.

## Control center and full-screen apps (macOS)

`MainWindow::showControlCenter` makes FUP a regular app first (Dock icon), then shows the window and, if the Space in view
is another app's full-screen window, moves the window to a normal desktop Space of that display
(`mac_effects::moveToDesktopIfFullScreen`, window-server Spaces calls) before activating, so the user is taken to the desktop.

## App list follows installs and uninstalls

The companion's `NotificationService` registers a receiver for `PACKAGE_ADDED` / `PACKAGE_REMOVED` while the listener is
connected (updates and FUP itself are ignored) and, after 2 s of quiet, resends the launcher list (`MsgHelper.syncLaunchers`).
The control center therefore updates when an app is installed or removed from anywhere, not only from FUP. versionCode 20.
