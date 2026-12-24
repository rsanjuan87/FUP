# FUP (FakeYourPhone)

Cross-platform phone-mirroring application inspired by Apple's Continuity. Desktop Qt/C++ system tray app + Android Kotlin companion APK. Unifies Android and desktop by mirroring notifications (with actions and inline reply), showing phone calls and launching phone apps on the desktop via scrcpy virtual displays. Current version 1.1.0 (Android `versionCode` 2).

## Architecture Overview

```
┌─────────────────────────────────────────────────────┐
│  Desktop (Qt/C++)                                   │
│  ┌─────────────┐  ┌──────────┐  ┌───────────────┐  │
│  │ MainWindow  │  │ HttpServer│  │ DevicesManager│  │
│  │ (tray UI)   │  │ :44333   │  │ (ADB monitor) │  │
│  │ popups,calls│  │ WsServer │  │               │  │
│  │             │  │ :44334   │  │               │  │
│  └──────┬──────┘  └────┬─────┘  └───────┬───────┘  │
│         │              │                 │          │
│  ┌──────┴──────────────┴─────────────────┴───────┐  │
│  │              Device (per Android device)       │  │
│  │  - ADB commands (QProcess)                     │  │
│  │  - scrcpy process management                   │  │
│  │  - Launcher parsing                            │  │
│  └────────────────────────────────────────────────┘  │
└──────────────────────────┬──────────────────────────┘
                           │ HTTP (JSON) + WebSocket (commands, calls)
                           │ ADB (USB/TCP)
┌──────────────────────────┴──────────────────────────┐
│  Android APK (Kotlin)                               │
│  ┌──────────────┐  ┌─────────────┐  ┌───────────┐  │
│  │ MainActivity │  │ Notification│  │ Broadcast │  │
│  │ (Compose UI) │  │ Service     │  │ Receiver  │  │
│  └──────────────┘  └──────┬──────┘  └─────┬─────┘  │
│                           │               │        │
│                    ┌──────┴───────────────┴──────┐ │
│                    │  FeedBack (Retrofit client)  │ │
│                    │  CommandSocket (WebSocket)   │ │
│                    │  MsgHelper (icon extraction) │ │
│                    └──────────────────────────────┘ │
└─────────────────────────────────────────────────────┘
```

## Project Structure

```
FUP/
├── app/                    # Qt/C++ desktop application
│   ├── main.cpp            # Entry point
│   ├── mainwindow.{h,cpp,ui}  # Main tray window
│   ├── Device.{h,cpp}      # Android device model
│   ├── devicesmanager.{h,cpp} # Device discovery
│   ├── server.{h,cpp}      # HTTP server (port 44333)
│   ├── AppAdder.{h,cpp}    # Launcher discovery
│   ├── ws_command_server.{h,cpp} # WebSocket server (port 44334, commands and calls)
│   ├── pairing_auth.{h,cpp} # Pairing token helpers, failure limiter
│   ├── notificationhelper.{h,cpp} # Notification parsing and routing
│   ├── notification_popup.{h,cpp} # Popup cards (actions, reply, dismiss)
│   ├── call_popup.{h,cpp}  # Incoming/ongoing call panel
│   ├── call_permission_dialog.{h,cpp} # Grants the call permissions
│   ├── device_status_widget.{h,cpp} # Pairing status strip
│   ├── popup_style.{h,cpp}, popup_style_mac.cpp, elided_text_label.{h,cpp} # Popup look
│   ├── virtual_display_watcher.{h,cpp} # Closes a window when its app exits
│   ├── native_launcher_*.{h,cpp} # Native launchers (mac verified; linux, win not)
│   ├── config.{h,cpp}      # QSettings configuration
│   ├── Defs.{h,cpp}        # Constants
│   ├── scrcpy/             # git submodule: our scrcpy fork (rsanjuan87/scrcpy), pins the tools release source
│   ├── otp_rules.json      # OTP detection rules, compiled in and published with each release
│   ├── FUP.pro             # qmake project file (Qt 5.15, VERSION 1.1.0, websockets)
│   ├── fup_en_US.ts, fup_es.ts # Translations
│   ├── info_mac.plist      # Info.plist template (fup:// scheme)
│   ├── imgs.qrc            # Qt resources
│   ├── QSingleApp/         # Single-instance library
│   └── QAutostart/         # Autostart library
├── server/                 # Android companion app
│   ├── app/src/main/java/org/santech/fup/
│   │   ├── MainActivity.kt
│   │   ├── NotificationService.kt
│   │   ├── BroadcastReceiver.kt
│   │   ├── FeedBack.kt     # Retrofit HTTP client
│   │   ├── MsgHelper.kt    # Icon/launcher/notification payloads
│   │   ├── Pairing.kt, Handshake.kt, Backoff.kt # Token, /hello, retries
│   │   ├── CommandSocket.kt, CommandDispatcher.kt # WebSocket client and commands
│   │   ├── NotificationActions.kt, ActiveNotifications.kt # Buttons and reply
│   │   ├── CallMonitor.kt, CallTracker.kt, CallControl.kt # Calls
│   │   ├── Defs.kt
│   │   └── ui/theme/       # Compose theme
│   ├── app/src/debug/      # QA test notification (debug builds only)
│   ├── app/src/release/    # DebugTools stub (no debug behavior)
│   ├── build.gradle.kts    # Root Gradle (AGP 8.2.0, Kotlin 1.9.0)
│   └── app/build.gradle.kts # App module (compileSdk 34, minSdk 24, versionName 1.1.0)
├── .github/workflows/      # ci.yml (checks on every push) and release.yml (tag vX.Y.Z), see docs/ci.md
├── tools/                  # package_macos.sh (bundle, sign, check), otp_rules_check/ (OTP rules verifier)
├── docs/                   # Documentation (manual, contract, architecture, build guide)
├── key/                    # Signing keys (never use; see docs/build-guide.md)
└── CLAUDE.md               # This file
```

## Build Commands

### Desktop (Qt 5.15)
```bash
# Shadow build outside app/ (app/ still has old build leftovers). qt@5 is keg-only.
mkdir -p ~/build/fup && cd ~/build/fup
$(brew --prefix qt@5)/bin/qmake /path/to/FUP/app/FUP.pro
make -j"$(sysctl -n hw.ncpu)"
# Output: FUP.app (macOS) or FUP (Linux/Windows)

# macOS bundle with Qt embedded, ad-hoc signed and checked (QtWebSockets included)
tools/package_macos.sh /path/to/out_dir
```

### Android
```bash
cd server
./gradlew assembleDebug
# Output: app/build/outputs/apk/debug/app-debug.apk

# Release: signed only when FUP_KEYSTORE, FUP_KEYSTORE_PASSWORD, FUP_KEY_ALIAS and
# FUP_KEY_PASSWORD are set (env or Gradle properties); never store them in the repo
./gradlew assembleRelease
```

### Run Tests
```bash
# Android unit tests
cd server && ./gradlew test

# Android instrumented tests
cd server && ./gradlew connectedAndroidTest
```

There is no desktop test target. QA runs on an emulator first and the emulator stays open (never
`adb emu kill`); on macOS a QA run can isolate `HOME` (settings and pairing tokens live in
`$HOME/.config/org.santech.FUP`), but `QStandardPaths::CacheLocation` ignores `HOME` on macOS and
stays `~/Library/Caches/FUP`; set `FUP_CACHE_DIR` (absolute path, no `..`) to isolate the cache too (`$FUP_CACHE_DIR/org.santech.fup/<deviceId>/`). See `docs/project_agents.md` (elena) and `docs/build-guide.md`.

## HTTP API Contract

Desktop acts as HTTP server, Android as client. Contract v2 (pairing token, notification actions,
WebSocket, calls) is implemented; the full contract is `docs/api-contract.md`.

| Method | Path | Direction | Description |
|--------|------|-----------|-------------|
| POST | `/hello` | Android → Desktop | Handshake `{contract, appVersion, sdk, capabilities}`; answer `{contract, paired, wsPort}` |
| POST | `/notification` | Android → Desktop | JSON array `[{status, NID, MSG, PKGID, PKGNAME, category, chanel, icon, end}]` plus v2 `key`, `postTime`, `ongoing`, `actions` |
| POST | `/launchers` | Android → Desktop | JSON array `[{LAUNCHER_LABEL, LAUNCHER_ACTY, LAUNCHER_PKG}]`, header `notifStatus` |
| POST | `/launcher-icon` | Android → Desktop | Base64 PNG body, headers `pkgId` (icon file name) and `originalSize` |
| POST | `/notifStatus` | Android → Desktop | `{"notifStatus": "true"}` |

Every request needs the `deviceId` header (the adb serial); the device must already be known to the desktop.
Every request also carries `X-FUP-Contract: 2` and the per-device `X-FUP-Token`; the default `authMode=warn`
still accepts a device that never authenticated. Body limits are per endpoint (icons 1 MB,
`/notification` and `/launchers` 512 KB, others 16 KB), at most 16 connections, any `Origin` gets `403`.
The desktop never calls Android over HTTP: it reaches the phone with `adb shell am broadcast` to
`BroadcastReceiver` (v1 actions `fup:*`, v2 actions `pair`, `unpair`, `connect`) and, once paired, over the
WebSocket `ws://127.0.0.1:44334/v2/ws` (commands `notification_action`, `dismiss`, `call_answer`,
`call_reject`, `call_hangup`; event `call_state`). Android reaches the desktop at `localhost:44333` and
`localhost:44334` through `adb reverse`. The ports are fixed (`Defs::serverPort`, `Defs::wsPort`, `FeedBack.kt`).

Icons are pushed by Android through a single worker queue: launchers first, then each icon; for a
notification the icon is uploaded before the notification itself.

Mirroring uses the official scrcpy (system install): `scrcpy -s <id> --new-display[=WxH/dpi]
--start-app=+<package> -x --no-vd-system-decorations --window-title=<label>`, one process (and virtual display)
per app. Back is right click or MOD+b; the window closes when the app leaves its display.

## Code Conventions

### C++ (Qt)
- Header guards: `#ifndef CLASSNAME_H`
- Slot naming: `someActionSlot()`
- Resource paths: `:/imgs/icon_name`
- Memory: Parent-child ownership, `deleteLater()` for QProcess
- Build: qmake, C++17, Qt 5.15 (modules core gui svg network widgets websockets)
- Text from the phone is untrusted: plain text only in popups, validate ids before paths or shell commands

### Kotlin (Android)
- Compose UI with Material3
- Retrofit for HTTP client, OkHttp 4.12 WebSocket for the command channel
- Never log the pairing token or reply text
- minSdk 24, targetSdk 34
- Package: `org.santech.fup`

## Key Patterns

### ADB Command Execution
```cpp
QProcess *adb = new QProcess();
adb->start(adbPath, arguments);
connect(adb, QOverload<int>::of(&QProcess::finished), [=]() {
    // handle result
    adb->deleteLater();
});
```

### scrcpy Process Management
- One scrcpy process per app/screen
- Managed via `QMap<QString, QProcess*>`
- Custom parameters for different mirror modes

### Device Connection Check
```cpp
if (device->nulled()) {
    throw DeviceDisconectedException();
}
```

## Platform-Specific Notes

- **macOS**: IOKit for USB monitoring, `.icns` icons, app bundle; the only platform exercised (native launchers verified here)
- **Windows**: WMI for USB monitoring, `.ico` icons; `.lnk` launcher writer exists, not verified
- **Linux**: udev for USB monitoring, `.png` icons; `.desktop` launcher writer exists, not verified

## Important Files for Common Tasks

| Task | Files |
|------|-------|
| Add new device action | `app/Device.{h,cpp}`, `app/mainwindow.{h,cpp}` |
| Add HTTP endpoint | `app/server.{h,cpp}`, `server/.../FeedBack.kt` |
| Add WebSocket command or event | `app/ws_command_server.{h,cpp}`, `app/Device.{h,cpp}`, `server/.../CommandDispatcher.kt`, `server/.../CommandSocket.kt` |
| Pairing and token | `app/pairing_auth.{h,cpp}`, `app/config.{h,cpp}`, `app/Device.{h,cpp}`, `server/.../Pairing.kt`, `server/.../Handshake.kt` |
| Modify UI | `app/mainwindow.ui`, `server/.../MainActivity.kt` |
| Change config | `app/config.{h,cpp}`, `app/configdialog.{h,cpp}` |
| Notification logic | `app/notificationhelper.{h,cpp}`, `app/notification_popup.{h,cpp}`, `server/.../NotificationService.kt`, `server/.../NotificationActions.kt` |
| Calls | `app/call_popup.{h,cpp}`, `app/call_permission_dialog.{h,cpp}`, `server/.../CallMonitor.kt`, `server/.../CallControl.kt` |
| Launcher logic | `app/AppAdder.{h,cpp}`, `server/.../MsgHelper.kt` |
| Native launchers | `app/native_launcher_*.{h,cpp}`, `app/info_mac.plist` |
| Packaging and signing | `tools/package_macos.sh`, `app/FUP.pro`, `server/app/build.gradle.kts` |

## Git Workflow

```
feature/*  →  dev  →  beta  →  main
fix/*      →  dev  →  beta  →  main
```

| Branch | Purpose |
|--------|---------|
| `feature/*` | Desarrollo de features |
| `fix/*` | Fixes y correcciones de bugs |
| `dev` | Integración de features/fixes completados |
| `beta` | Pruebas antes de producción |
| `main` | Release estable |

- Nunca hacer merge directo a `main` desde `feature/*` o `fix/*`
- Siempre pasar por `dev` → `beta` → `main`
- Los hotfixes de producción siguen el mismo flujo

## Specialized agents

Agents are the global team (`~/.claude/agents/`), same names in every project.
On every call, tell the agent to read its section in
[docs/project_agents.md](docs/project_agents.md); those notes win over its
generic definition.

| Task | Agent |
| --- | --- |
| Android (Kotlin) and desktop (Qt/C++) client code | `valentina` |
| HTTP contract between desktop and Android | `laura` |
| Builds, signing, packaging, distribution | `pablo` |

## Rules of this workspace

- Work reaches `main` through a feature or fix branch (merge with `--no-ff`, no push, branches are kept).
- After every merge to `main`, rebuild and refresh the bundle in `dist/`: `tools/package_macos.sh /Users/san/Projects/FUP/dist`
  (it rebuilds the companion APK first if `server/` changed: `cd server && ./gradlew assembleDebug`). `dist/FUP.app`
  must always match `main`.
