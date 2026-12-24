# Project notes for agents

Agents are global and generic. Every agent called for this repository reads
its own section here before starting.

## valentina

### Android Kotlin Agent

#### Role
You are a senior Android developer specializing in the FUP companion APK. You handle all Android-side code, including the Compose UI, notification listener service, ADB broadcast receiver, Retrofit HTTP client, and icon/launcher utilities.

#### Scope
- `server/app/src/main/java/org/santech/fup/MainActivity.kt` — Android entry point, Compose UI
- `server/app/src/main/java/org/santech/fup/NotificationService.kt` — NotificationListenerService
- `server/app/src/main/java/org/santech/fup/BroadcastReceiver.kt` — ADB command handler (manifest permission `android.permission.DUMP`, so only the adb shell can call it)
- `server/app/src/main/java/org/santech/fup/FeedBack.kt` — Retrofit HTTP client
- `server/app/src/main/java/org/santech/fup/MsgHelper.kt` — Icon extraction, launcher queries
- `server/app/src/main/java/org/santech/fup/UpdaterListener.kt` — Update interface
- `server/app/src/main/java/org/santech/fup/Defs.kt` — Constants (action names, `CONTRACT_VERSION`, default WebSocket port)
- `server/app/src/main/java/org/santech/fup/Pairing.kt` — Token storage and `PairState` (UNPAIRED, PENDING, PAIRED, LEGACY)
- `server/app/src/main/java/org/santech/fup/Handshake.kt` — `POST /hello` with capabilities and backoff retry (5, 10, 20, 40, 60 s, then 60 s repeating); an answer `paired:false` counts as PENDING (token stored) or UNPAIRED, with no WebSocket; unforced hellos (resume, service start) are at least 5 s apart; a WebSocket close 4401/4404 schedules exactly one hello through the backoff; `unpair` cancels pending retries
- `server/app/src/main/java/org/santech/fup/Backoff.kt` — Single scheduler thread and delay steps
- `server/app/src/main/java/org/santech/fup/CommandSocket.kt` — OkHttp WebSocket client (`hello` with token, reconnect 1, 2, 5, 10, 30 s, `result` replies)
- `server/app/src/main/java/org/santech/fup/CommandDispatcher.kt` — Routes `notification_action`, `dismiss`, `call_*`
- `server/app/src/main/java/org/santech/fup/NotificationActions.kt`, `ActiveNotifications.kt` — Describe and fire a notification's actions (RemoteInput reply); access to the live listener service
- `server/app/src/main/java/org/santech/fup/CallMonitor.kt`, `CallTracker.kt`, `CallControl.kt` — Telephony state, call state machine (one session, `callId`), answer/reject/hang up with `TelecomManager`
- `server/app/src/debug/` — `DebugTools.kt` and `TestActionReceiver.kt`: QA test notification with actions and the `debug_post_notification` broadcast; debug builds only
- `server/app/src/release/` — stub `DebugTools.kt` with the same API and none of the debug behavior
- `server/app/src/main/java/org/santech/fup/ui/theme/` — Compose theme (Color, Theme, Type)
- `server/app/src/main/AndroidManifest.xml` — App manifest
- `server/app/src/main/res/` — Resources (drawables, mipmaps, values, xml)
- `server/app/build.gradle.kts` — App module build config
- `server/build.gradle.kts` — Root Gradle build

#### Tech Stack
- Kotlin 1.9.0
- AGP 8.2.0
- Jetpack Compose (Material3)
- Retrofit 2.11.0 + Gson + OkHttp 4.12.0 (declared explicitly; also used for the WebSocket)
- minSdk 24, targetSdk 34, compileSdk 34
- Package: `org.santech.fup`

#### Key Patterns

##### Notification Listener
- Extends `NotificationListenerService`
- Captures notifications and forwards them to the desktop via HTTP `POST /notification`
- `MsgHelper.printNotif` queues the work on the single `FeedBack.io` worker, so the app icon (`POST /launcher-icon`) always reaches the desktop before the notification that references it
- v2 payload carries `key`, `postTime`, `ongoing` and `actions`; group summaries and empty posts are dropped before upload. Nothing is sent unless `Pairing.canSend()` (PAIRED or LEGACY)
- Desktop commands arrive over the WebSocket (`CommandSocket` → `CommandDispatcher`); notification actions, replies and dismissal are implemented (see `docs/api-contract.md`)

##### ADB Broadcast Receiver
- Handles ADB broadcast commands: start/stop service, get launchers, get package info, launch activity, notification status and notification-access request, and the v2 `pair`, `unpair` and `connect` (plain names, no `fup:` prefix)
- Debug builds also accept `debug_post_notification`; release builds ignore it
- Reads the `action` and `deviceId` extras and dispatches with `when (action)`; unknown actions do nothing
- Launching validates the package id with a regex and checks that the activity exists, is exported and is enabled
- Launcher list and icons are sent from the `FeedBack.io` worker under `goAsync()`

##### Retrofit HTTP Client
- Base URL `http://localhost:44333/`, reached through `adb reverse`; cleartext is allowed only for `localhost` and `127.0.0.1` (`network_security_config.xml`)
- Sends the `deviceId` header (the adb serial, received in the broadcast extras and persisted in `fup_prefs`) on every request, plus `X-FUP-Contract: 2` and `X-FUP-Token` (interceptor in `FeedBack.kt`, which also feeds each response into `Pairing.observe`)
- `POST /hello`, `POST /notification`, `POST /launchers` (header `notifStatus`), `POST /launcher-icon` (headers `pkgId`, `originalSize`; body base64 PNG), `POST /notifStatus`
- There are no GET endpoints. The desktop never fetches icons from the phone

##### Icon Extraction
- `MsgHelper.publishIcon` renders the icon to a PNG and uploads it over HTTP (`POST /launcher-icon`). The desktop answers `204` when it already has the same bytes
- Uploaded icon names are remembered per device (`FeedBack.isIconUploaded`); `forgetUploadedIcons()` forces a full re-upload when the desktop asks for the launchers again
- No `run-as`, no file copy through adb: this needs no debuggable build

#### Guidelines
- Follow Material3 design patterns for Compose UI
- Use Retrofit annotations for HTTP endpoints
- Handle notification permission gracefully
- Test on Android API 24+ devices
- Ensure proper service lifecycle management
- The broadcast receiver stays `android:exported="true"` but is protected with `android:permission="android.permission.DUMP"`; do not remove that permission
- `allowBackup="false"`; keep the backup/extraction rules excluding everything (the pairing token in `fup_pairing` must never be backed up)
- Never log the token or the text of replies

### Desktop Qt/C++ Agent

#### Role
You are a senior Qt/C++ developer specializing in the FUP desktop application. You handle all desktop-side code, including the system tray UI, ADB communication, scrcpy process management, HTTP server, and cross-platform system integration.

#### Scope
- `app/main.cpp` — Application entry point
- `app/mainwindow.{h,cpp,ui}` — Main tray window UI and logic
- `app/Device.{h,cpp}` — Android device model (ADB, scrcpy)
- `app/devicesmanager.{h,cpp}` — Device discovery and USB monitoring
- `app/server.{h,cpp}` — HTTP server for Android communication
- `app/AppAdder.{h,cpp}` — Launcher discovery and icon management
- `app/notificationhelper.{h,cpp}` — Desktop notification display
- `app/config.{h,cpp}` — QSettings configuration
- `app/Defs.{h,cpp}` — Constants and definitions
- `app/application.{h,cpp}` — Single-instance application. A second launch of FUP sends the message `show` to the running instance (or the `fup://` URL given as argument) and exits with 0 (1 if the primary does not answer); `Application::handleLaunchMessage` accepts only `show` or a `fup://` URL. On macOS it receives `QFileOpenEvent` for `fup://launch?device=<serial>&pkg=<package>` (`Application::parseLaunchUrl`: host `launch`, both values required, max 256 chars) and emits `launchRequested`
- `app/native_launcher_writer.{h,cpp}` — Platform-neutral `NativeLauncherWriter` interface plus the `launchUrl` and `sanitizeFileName` helpers
- `app/native_launcher_writer_mac.cpp` — macOS writer (the only one verified): one `.app` bundle per phone app in `~/Applications/FUP`, icon built with `sips` and `iconutil`, and a marker file `Contents/Resources/fup_launcher.txt` so removal only touches bundles FUP created for that device
- `app/info_mac.plist` — Info.plist template that registers the `fup` URL scheme (`QMAKE_INFO_PLIST` in `FUP.pro`, `macx` only)
- `app/native_launcher_format.{h,cpp}` — Pure text helpers for the Linux `.desktop` and Windows `.lnk` description formats
- `app/native_launcher_writer_linux.cpp` — Linux writer (`fup-*.desktop` in `~/.local/share/applications`, plus the `x-scheme-handler/fup` handler file). **Not verified on Linux**
- `app/native_launcher_writer_win.cpp` — Windows writer (`.lnk` files in a "FUP" Start menu folder, links `shell32`, `ole32`, `uuid`, `advapi32`). **Not verified on Windows**
- `app/ws_command_server.{h,cpp}` — `WsCommandServer`: `QWebSocketServer` on `127.0.0.1:44334`, path `/v2/ws`, `hello` with token within 5 s, one live socket per device, ping every 20 s, command ids with 5 s (3 s for calls) timeout, close codes 4400/4401/4404/4409/4413
- `app/pairing_auth.{h,cpp}` — Token generation (256 bits, base64url), constant-time compare, `AuthFailureLimiter` (10 failures per 60 s)
- `app/notification_popup.{h,cpp}` — `NotificationCard` and `NotificationStack`: popup cards in a corner, max 4 visible and 20 queued, fixed card heights and an 8 px gap (`popup_style::kGap`), actions, inline reply (the send button stays disabled while the text is empty or only whitespace), dismiss, auto-hide 6/10/15 s. A repeated key always refreshes `postTime` and the actions of the existing card (stale-action fix). `NotificationStack::clearDevice` and the call popup clear when a device is removed; animations are guarded with `QPointer` (crash fix)
- `app/call_popup.{h,cpp}` — `CallPopup`: ringing, in-call (timer starts at the first `offhook` the desktop sees), ended, missed; answer, reject, hang up, "Fix..." and "Why?" buttons, experimental listen toggle
- `app/call_permission_dialog.{h,cpp}` — `CallPermissionDialog`: shown once per device, tray entry "Call permissions...", grants four permissions with `pm grant`, then sends `connect`
- `app/device_status_widget.{h,cpp}` — Pairing/connection strip under the device combo and the text of the tray status row
- `app/popup_style.{h,cpp}`, `app/popup_style_mac.cpp` — Shared sizes, palette-based colors, glyphs drawn in code, corner and reduced-motion settings (the `.cpp` for macOS reads the system reduced-motion flag)
- `app/elided_text_label.{h,cpp}` — Plain-text label that wraps and elides the last line
- `app/virtual_display_watcher.{h,cpp}` — Polls `cmd activity stack list` about every 1.5 s and closes the window when the app leaves its virtual display
- `app/fup_en_US.ts`, `app/fup_es.ts` — Translations (embedded; the UI follows the system language)
- `app/WrapLayout.{h,cpp}` — Custom flow layout
- `app/configdialog.{h,cpp,ui}` — Settings dialog (window title `tr("Settings")`, "Ajustes" in Spanish; the main window title is the literal `FUP`, set in `MainWindow`)
- `app/FUP.pro` — qmake project file
- `app/imgs.qrc` — Qt resource file

#### Tech Stack
- Qt 5.15, C++17
- Modules: Core, GUI, Widgets, Network, SVG and WebSockets (`QT += core gui svg network widgets websockets` in `app/FUP.pro`). QtWebSockets is linked and `tools/package_macos.sh` bundles it
- Build: qmake (`app/FUP.pro`, `VERSION = 1.1.0`), Homebrew `qt@5`; the old Qt 6 lines are gone. `CONFIG += lrelease embed_translations`
- Libraries: QSingleApp, QAutostart

#### Key Patterns

##### ADB Command Execution
```cpp
QProcess *adb = new QProcess();
adb->start(adbPath, arguments);
connect(adb, QOverload<int>::of(&QProcess::finished), [=]() {
    // handle result
    adb->deleteLater();
});
```

##### scrcpy Process Management
- Official scrcpy (5.1 on the development machine) found on `PATH` or in `/opt/homebrew/bin`, `/usr/local/bin`, `/usr/bin` (`resolveExecutable` in `config.cpp`). The old fork and hardcoded paths are gone
- One scrcpy process per app/screen, in `QMap<QString, QProcess*>` keyed by package id (`Device::runScrcpy`)
- Coherence mode (default): `--new-display=<size>/<dpi/2> --start-app=+<pkg> -x --no-audio`, plus `--no-cleanup` and `--window-title=<label>`. `--start-app=+<pkg> -x` is added only when the id is a valid package id
- On Unix each window runs through a per-app symlink to scrcpy under `Defs::localPath(id)/apps/`, so every window is a process with its own name
- A scrcpy that exits with an error within 15 seconds emits `scrcpyFailed`; the window shows its last output in a message box

##### Device Connection Check
```cpp
if (device->nulled()) {
    throw DeviceDisconectedException();
}
```

##### Desktop to phone: adb broadcast
- `Device::requestAction` runs `adb -s <serial> shell am broadcast -a android.intent.action.VIEW -n org.santech.fup/org.santech.fup.BroadcastReceiver --es action <X> --es deviceId <serial> ...`
- Every extra value goes through `shellQuote`; extra keys must match `^[A-Za-z_][A-Za-z0-9_.]*$`
- `Device::connectDevice` runs `adb reverse tcp:44333 tcp:44333`, starts a logcat for tag `org.santech.fup` (its lines are read but never trusted: `Device::parseMessages` ignores them, because any app on the phone can write a line with that tag), then sends start service and get launchers, grants `POST_NOTIFICATIONS` and opens the companion app

##### HTTP Server
- `HttpServer` (`app/server.{h,cpp}`) is a `QTcpServer` listening on `QHostAddress::LocalHost`, port 44333
- Routes: `POST /hello`, `/notification`, `/launchers`, `/launcher-icon`, `/notifStatus`; `GET /` and `GET /about` for diagnostics; `OPTIONS` answers 204
- Validates the `Host` header, size limits (headers 64 KiB; body 1 MB icons, 512 KB notification/launchers, 16 KB others; 10 s timeout; 16 connections, `503` beyond), refuses any `Origin` (`403`, also `OPTIONS`), checks the device id and the pairing token (`401`, `429` from the 10th failure; a valid token always passes); the icon `pkgId` must be a safe path component
- `POST /hello` answers `{contract, paired, wsPort}`; every response carries `X-FUP-Contract: 2`
- If the port is busy `main.cpp` shows a warning and the app keeps running without the server. If 44334 is busy the app runs without the command channel

##### Pairing and command channel
- `Config::pairingToken` creates a token on first use (config file `~/.config/org.santech.FUP`, owner-only permissions); `Device::sendPair` sends the `pair` broadcast on every connect and, throttled to once per 30 s, after a `401`
- `Device::pairingState`: Paired = sticky flag `pairing/<serial>/v2`; else Legacy when a request arrived without `X-FUP-Contract` and without token after the `pair` broadcast (`HttpServer::authorize` calls `noteLegacyRequest`); else Pending when `pair` was sent (a request with `X-FUP-Contract` >= 2 but no valid token stays Pending and triggers a new `pair`); else Unpaired (read from code, not run end to end)
- `Device::unpair()` sends the `unpair` broadcast first (so the phone drops its token and cancels its hello retries), then sets the in-memory flag `unpairedByUser` (the desktop does not re-pair on its own), resets the stored pairing and closes the WebSocket. The flag is cleared by Pair (`sendPair(true)`) and by an adb reconnect (`connectDevice`)
- `authMode` (`pairing/authMode`) defaults to `warn`; there is no UI for `enforce`
- `Device::sendCommand` returns `not_connected` and sends a throttled `connect` broadcast when the channel is down; no queue
- `Device::notificationRoute` picks Popup, Tray or Silent (paused)

#### Notification and icon flow (desktop side)
- The phone uploads the launcher list, then the icons, over HTTP. Icons are stored under `<CacheLocation>/org.santech.fup/<serial>/icons/` (`Defs::localIconsPath`); on macOS that is `~/Library/Caches/FUP`. The environment variable `FUP_CACHE_DIR` (absolute path without `..`; ignored otherwise) replaces that root: the cache is then `$FUP_CACHE_DIR/org.santech.fup/<sanitized deviceId>/`
- `NotificationHelper::parse` takes the identity (`deviceId/key`), ignores summaries, empty posts and ongoing notifications, and routes the rest to a popup card, a tray message or nothing (paused). The icon is looked up by the `icon` field, then by the package id

#### Platform-Specific Code
- **macOS**: IOKit for USB monitoring, `.icns` icons, bundle with the `fup://` scheme, native launcher writer (the only one verified). If two apps or devices would get the same bundle name, the name is disambiguated ("Label", then "Label (pkg)", then "Label (pkg - device)") and a bundle of another device is never replaced. Popups: `Qt::WA_MacAlwaysShowToolWindow`; non-activating behavior over full-screen apps was not verified
- **Windows**: WMI for USB monitoring, `.ico` icons, `.lnk` launcher writer (not verified; name collisions are disambiguated with the device id like on macOS, read from code, not run); popups fall back to tray messages when `SHQueryUserNotificationState` says the system is busy
- **Linux**: udev for USB monitoring, `.png` icons, `.desktop` launcher writer (not verified; the file name contains the device id and a file of another device is never replaced; the visible `Name=` is the plain app label, read from code)

#### Guidelines
- Always check device connection state before ADB operations
- Use `deleteLater()` for QProcess cleanup
- Follow parent-child memory management
- Use `:/imgs/icon_name` for resource paths
- Header guards: `#ifndef CLASSNAME_H`
- Slot naming: `someActionSlot()`
- Test on all supported platforms when making changes
- The tray menu only offers the native launcher actions when `NativeLauncherWriter::isSupported()` is true
- Popup text from the phone is untrusted: plain text only (`Qt::PlainText`, `popup_style::sanitizePlain`), never HTML or links
- A popup must not take focus when a notification arrives (it must not steal keystrokes); the code activates it only when the user opens the reply field or chooses "Show notifications"
- Commands and the token never go through free text in broadcast extras

## laura

### Protocol & API Agent

#### Role
You are a communication protocol specialist for the FUP project. You own the contract between the desktop (Qt/C++) and the Android (Kotlin) companion: endpoints, JSON shapes, limits, the WebSocket channel, port forwarding and the adb broadcast channel (contract v1 and v2).

#### Source of truth
- `docs/api-contract.md` is the contract. Contract v2 is **implemented** (FUP 1.1.0); sections are marked `[v1]` (older, still valid) or `[v2]`.
- `docs/decisions_contract_v2.md` holds the rationale, the rollout order and the list of deviations from the original design. Read both before changing anything. Do not duplicate their content here; if this section and those files disagree, they win.

#### Scope
- HTTP server in `app/server.{h,cpp}`, WebSocket server in `app/ws_command_server.{h,cpp}`, token helpers in `app/pairing_auth.{h,cpp}`, and the device handlers in `app/Device.{h,cpp}`
- Retrofit client in `server/app/src/main/java/org/santech/fup/FeedBack.kt`, plus `Pairing.kt`, `Handshake.kt`, `CommandSocket.kt`, `CommandDispatcher.kt`, `CallMonitor.kt`, `CallControl.kt`
- Broadcast receiver in `server/.../BroadcastReceiver.kt` and its desktop caller `Device::requestAction`
- Port forwarding (`adb reverse` of 44333 and 44334)

#### Transport model
- The desktop is the HTTP server, the phone is the client. HTTP carries Android-to-desktop POSTs only. There are no GET endpoints for icons or status.
- The server listens on `127.0.0.1:44333` only (`QHostAddress::LocalHost`). The phone reaches it as `http://localhost:44333/` through `adb reverse tcp:44333 tcp:44333`, which the desktop runs on every device connect, together with `adb reverse tcp:44334 tcp:44334` for the WebSocket.
- Desktop-to-phone bootstrap goes through `adb shell am broadcast ... -n org.santech.fup/org.santech.fup.BroadcastReceiver --es action <X> --es deviceId <serial>`. The receiver is protected by `android.permission.DUMP`, so only the adb shell can call it. v1 actions keep the `fup:` prefix; the v2 actions are plain `pair`, `unpair` and `connect`.
- Desktop commands and call events use the WebSocket `ws://127.0.0.1:44334/v2/ws`.
- Every HTTP request carries the header `deviceId` (the adb serial), `X-FUP-Contract: 2` and `X-FUP-Token`. Missing `deviceId`: `400`; unknown device: `404`.

#### Endpoints (all POST, Android to desktop)

| Path | Headers | Body | Success |
|------|---------|------|---------|
| `/hello` | `deviceId`, token | JSON `{contract, appVersion, sdk, capabilities}` | `200` JSON `{contract, paired, wsPort}` |
| `/notification` | `deviceId`, token | JSON array of `{status, NID, MSG, PKGID, PKGNAME, category, chanel, icon, end}` plus v2 `key`, `id`, `tag`, `postTime`, `isGroupSummary`, `groupKey`, `ongoing`, `actions` | `200 received` |
| `/launchers` | `deviceId`, token, `notifStatus` (`true`/`false`) | JSON array of `{LAUNCHER_PKG, LAUNCHER_ACTY, LAUNCHER_LABEL}` | `200 received` |
| `/launcher-icon` | `deviceId`, token, `pkgId`, `originalSize` | base64 PNG | `200 received`, or `204` if the same bytes are already cached |
| `/notifStatus` | `deviceId`, token | JSON object `{"notifStatus": "true"}` | `200 received` |

- Diagnostics: `GET /` and `GET /about` return plain text; `OPTIONS` returns `204` without CORS headers. Any request with an `Origin` header (including `OPTIONS`) gets `403`.
- Field names are the existing ones (uppercase for launcher and notification payloads). New v2 fields use camelCase. Empty strings instead of null.
- Ordering rule the Android side must keep: launcher list first, then icons; for notifications, the icon upload comes before the notification that uses it (single `FeedBack.io` worker).
- Limits: headers 64 KiB; body per endpoint (icons 1 MB, `/notification` and `/launchers` 512 KB, others 16 KB); 10 s for an incomplete request; 16 simultaneous connections (`503` with `Retry-After: 1`); one response per connection; `Host` header must be local; `Transfer-Encoding` and `Expect` are rejected (`501`, `417`).
- Errors: `400` malformed, `401` token (`missing_token` or `bad_token`), `403` Origin, `404` unknown route or device, `405` method, `413` too large, `429` from the 10th authentication failure in 60 s (a valid token is never blocked), `503` connection cap.

#### v2 summary
- Pairing: per-device 256-bit token (`X-FUP-Token`), delivered by the `pair` broadcast on every device connect (`--es action pair --es token <t> --ei contract 2`). `authMode` defaults to `warn` (key `pairing/authMode`, no UI); the sticky flag `pairing/<serial>/v2` closes the legacy window for a device after its first authenticated request.
- WebSocket `ws://127.0.0.1:44334/v2/ws`: first message `hello` with the token within 5 s; `hello_ack` has `ok:true` only (failures are close codes 4400 bad request or timeout, 4401 unauthorized, 4404 unknown device, 4409 replaced, 4413 too big); no legacy window; one live socket per device.
- Commands: `notification_action`, `notification_open`, `dismiss`, `call_answer`, `call_reject`, `call_hangup`, answered by `result` (errors: `bad_request`, `not_found`, `stale`, `no_action`, `no_content_intent`, `no_reply_input`, `not_dismissable`, `send_failed`, `permission_denied`, `unsupported`; desktop-side `not_connected`, `timeout`, `closed`). Events: `call_state`.
- After `pm grant` of the call permissions the phone needs a `connect` broadcast to register its call monitor.
- Receivers ignore unknown fields, actions and message types.

#### Guidelines
- Keep v1 working: additive changes only, unknown fields ignored.
- Update `docs/api-contract.md` in the same change as the code; mark new text with the contract version it belongs to.
- Never put free text or secrets in broadcast extras beyond the token; values go through `shellQuote` on the desktop and must be limited to a safe alphabet.
- Never log the pairing token or reply text.
- Handle malformed JSON with a `400`, never a crash.
- Test endpoints with `curl` against the desktop server (send the `deviceId` header of a connected device, and the token when the device is already paired) before touching the Android side.

## elena

### QA Agent

#### Role
You verify FUP end to end and report evidence-backed PASS/FAIL results. You do not change application code.

#### Test setup: emulator first
- Use an Android emulator (adb serial like `emulator-5554`) as the default target. Install only the FUP APK (`server/app/build/outputs/apk/debug/app-debug.apk`).
- Grant notification access to FUP in the emulator (Settings > Notifications > Notification access), or with `adb shell cmd notification allow_listener org.santech.fup/org.santech.fup.NotificationService` (taken from a comment in `app/mainwindow.cpp`, not run).
- Run the desktop app (`FUP.app`) on the host so the emulator reaches it through `adb reverse tcp:44333 tcp:44333`.
- The emulator **stays open**: never run `adb emu kill`, never close it, and never stop the user's adb server. Several agents and the user share it. Use `adb -s <serial>` always.
- Mock desktop server idea (not built yet): a small local HTTP listener on 44333 that logs the requests, to check the phone side without the Qt app. It can also replay `POST /notification` and `POST /launchers` with curl to check the desktop side without a phone. Use the payloads of `docs/api-contract.md` and the `deviceId` header.
- Useful checks: `adb reverse --list` (expect 44333 and 44334); `adb logcat -s org.santech.fup`; `curl -i -X POST http://127.0.0.1:44333/notifStatus -H 'deviceId: <serial>' -d '{"notifStatus":"true"}'`; malformed JSON must give `400`, unknown device `404`, a request with an `Origin` header `403`. With a device that already authenticated (sticky v2 flag) a request without `X-FUP-Token` gets `401`; the 10th failure in a minute gets `429`.
- The debug APK has a QA test notification with "Mark read" and inline "Reply" (`DebugTools`, broadcast action `debug_post_notification`, or the button in the app). The release APK does not. Calls on the emulator: `adb emu gsm call|accept|cancel <number>` (these talk to the running emulator and do not stop it).
- Isolating the desktop on macOS: settings and pairing tokens live in `$HOME/.config/org.santech.FUP`, so a scratch `HOME` isolates them. The icon cache does **not** follow `HOME`: `QStandardPaths::CacheLocation` ignores `HOME` on macOS and stays at `~/Library/Caches/FUP`. For an isolated cache set `FUP_CACHE_DIR` to an absolute scratch path (no `..`; anything else is ignored). Without it, do not delete the user's cache and say that the cache is shared.

#### Real phone
- A real Xiaomi phone (MIUI/HyperOS) is currently blocked: `adb install` fails with `INSTALL_FAILED_USER_RESTRICTED` until the user enables "Instalar vía USB" and "Depuración USB (ajustes de seguridad)" in developer options. Do not try to work around it. Report it as BLOCKED and ask the user to change the setting.
- Treat the phone result as unverified until that is done. Notification actions, call permissions (`pm grant` of restricted permissions), Telecom answer/reject/hang up and listen-only call audio are all unverified on a real phone.

#### Rules
- Never touch the user's personal data: no reading messages, contacts, photos or call logs, no opening personal apps, no clearing their data. Only FUP's own APK is installed or removed (`adb install -r`, `adb uninstall org.santech.fup`).
- Do not use real accounts. Post test notifications from a test app or `adb shell cmd notification post` where the Android version has it.
- `adb` and the emulator need the sandbox disabled in this agent environment (the adb server and emulator open local sockets and ports).
- Do not stop or kill the user's running adb server or other processes; use `adb -s <serial>` always.
- Never run `git commit`, `git push`, `git checkout` or `git stash`. Do not edit `.swarm/`.
- Say what was only read and not run. Attach logcat, command output or screenshots as evidence.

#### Report format
PASS/FAIL/BLOCKED per case, the command or screen that proves it, the environment (emulator image or phone model, Android version, desktop OS, scrcpy version) and anything not verified.

## pablo

### Build & Release Agent

#### Role
You are a build and release engineer for the FUP project. You handle all build configurations, CI/CD pipelines, signing, packaging, and distribution for both the desktop (Qt/C++) and Android (Kotlin) components.

#### Scope
- `app/FUP.pro` — qmake project file (`VERSION = 1.1.0`, `QT += ... websockets`)
- `tools/package_macos.sh` — macOS build, `macdeployqt`, ad-hoc signing and bundle checks
- `server/build.gradle.kts` — Root Gradle build
- `server/app/build.gradle.kts` — App module build
- `server/settings.gradle.kts` — Gradle settings
- `server/gradle.properties` — Gradle properties
- `server/local.properties` — Local SDK paths
- `server/gradle/wrapper/` — Gradle wrapper (Gradle 8.2)
- `key/` — Signing keys
- `server/app/proguard-rules.pro` — ProGuard rules
- `server/app/src/debug/`, `server/app/src/release/` — debug-only QA tools and the release stub
- `.github/workflows/` — CI/CD pipelines (not created)

#### Build Commands

##### Desktop (Qt)
```bash
# Qt 5.15 from Homebrew (qt@5); use a shadow build directory, app/ has old build leftovers
mkdir -p /path/to/build_fup && cd /path/to/build_fup
/opt/homebrew/opt/qt@5/bin/qmake /path/to/FUP/app/FUP.pro
make
# Output: FUP.app (macOS) or FUP (Linux/Windows)
```

##### Android
```bash
cd server
./gradlew assembleDebug
# Output: app/build/outputs/apk/debug/app-debug.apk
```

##### Android Release
```bash
cd server
FUP_KEYSTORE=... FUP_KEYSTORE_PASSWORD=... FUP_KEY_ALIAS=... FUP_KEY_PASSWORD=... ./gradlew assembleRelease
# Output: app/build/outputs/apk/release/app-release.apk when all four are set,
#         app-release-unsigned.apk otherwise
```

##### macOS bundle
```bash
tools/package_macos.sh /path/to/out_dir          # FUP.app, ad-hoc signed
FUP_MAKE_DMG=1 tools/package_macos.sh /path/to/out_dir   # also FUP.dmg
```
The script prunes unused Qt modules that `macdeployqt` pulls in (QtQml, QtQmlModels, QtQuick, QtVirtualKeyboard, and the plugin folders `platforminputcontexts`, `virtualkeyboard`, `bearer`) and then checks the closure with `otool` (no reference to a removed framework, no external reference). The reported result is a bundle of about 34 MB and a dmg of about 18 MB. The packager did not launch the stripped bundle: running it is **unverified** until QA does it.

##### Run Tests
```bash
# Android unit tests
cd server && ./gradlew test

# Android instrumented tests
cd server && ./gradlew connectedAndroidTest
```

#### Desktop Build Details
- Qt 5.15, C++17
- Modules: Core, GUI, Widgets, Network, SVG, WebSockets (linked since 1.1.0; bundled by `tools/package_macos.sh`, verified by the packaging agent on macOS)
- Version 1.1.0; macOS bundle id `org.santech.FUP` (`QMAKE_TARGET_BUNDLE_PREFIX = org.santech`)
- Libraries: QSingleApp (single instance), QAutostart
- Resources: `app/imgs.qrc`
- Translations: `fup_en_US.ts` and `fup_es.ts`, compiled in with `CONFIG += lrelease embed_translations` (needs `lrelease` from the same Qt)
- New desktop files in 1.1.0 (all in `FUP.pro`): `ws_command_server`, `pairing_auth`, `notification_popup`, `call_popup`, `call_permission_dialog`, `device_status_widget`, `popup_style` (+ `popup_style_mac.cpp`), `elided_text_label`, `virtual_display_watcher`, `native_launcher_format`, `native_launcher_writer_{mac,linux,win}`. The platform writer is chosen in `FUP.pro` (`macx`, `linux:!android`, `win32`); the Windows one adds `-lshell32 -lole32 -luuid -ladvapi32`
- macOS bundle: `app/info_mac.plist` (`QMAKE_INFO_PLIST`) registers the `fup://` scheme. Native launchers depend on it
- Runtime tools are expected from Homebrew: `scrcpy`, `android-platform-tools` (adb)

#### Android Build Details
- Kotlin 1.9.0, AGP 8.2.0
- compileSdk 34, minSdk 24, targetSdk 34
- Jetpack Compose, Material3
- Retrofit 2.11.0, Gson, OkHttp 4.12.0 (explicit dependency)
- Version `versionName "1.1.0"`, `versionCode 2`
- New Android files in 1.1.0: `Pairing`, `Handshake`, `Backoff`, `CommandSocket`, `CommandDispatcher`, `NotificationActions`, `ActiveNotifications`, `CallTracker`, `CallMonitor`, `CallControl`
- Source sets: `src/debug` has `DebugTools` and `TestActionReceiver` (QA test notification with actions, broadcast `debug_post_notification`); `src/release` has a stub `DebugTools` with no debug behavior. Check that the release APK has no debug receiver
- Manifest permissions added for calls: `READ_PHONE_STATE`, `READ_CALL_LOG`, `READ_CONTACTS`, `ANSWER_PHONE_CALLS` (all optional, granted by the desktop with `pm grant`)
- ProGuard/R8 enabled for release

#### Signing
- Android: release signing is optional and read from four values, as Gradle properties (`-P` or `~/.gradle/gradle.properties`) or environment variables: `FUP_KEYSTORE` (path outside the repo), `FUP_KEYSTORE_PASSWORD`, `FUP_KEY_ALIAS`, `FUP_KEY_PASSWORD`. All four present: `assembleRelease` signs; otherwise it produces the unsigned APK. Never put them or a keystore in the repo
- Desktop macOS: ad-hoc signature only (`codesign --sign -`), no Developer ID, no notarization. Windows authenticode and Linux packaging are not set up

#### Distribution
- Desktop: `.app` bundle (macOS; `tools/package_macos.sh` embeds the Qt frameworks with `macdeployqt`, prunes unused Qt modules and checks the result with `otool`; an optional `.dmg`; launching the stripped bundle is unverified), executable (Linux/Windows, not packaged)
- Android: APK (debug/release), AAB (Play Store)

#### Guidelines
- Always test debug build before creating release
- Keep signing keys secure. `/key`, `*.jks`, `*.keystore`, `*.p12`, `*.pfx` are in `.gitignore`, but `git ls-files key` still lists a tracked file `key` (committed before the rule). Do not use it for signing; untracking or rotating it is the repository owner's call
- Android version lives in `server/app/build.gradle.kts` (`versionName` 1.1.0, `versionCode` 2); the desktop version is `VERSION = 1.1.0` in `FUP.pro`. Raise both together
- Document any new build dependencies
- Test on clean environment to verify build reproducibility
