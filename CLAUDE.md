# FUP (FakeYourPhone)

Cross-platform phone-mirroring application inspired by Apple's Continuity. Desktop Qt/C++ system tray app + Android Kotlin companion APK. Unifies Android and desktop by mirroring notifications and launching phone apps on the desktop via scrcpy virtual displays.

## Architecture Overview

```
┌─────────────────────────────────────────────────────┐
│  Desktop (Qt/C++)                                   │
│  ┌─────────────┐  ┌──────────┐  ┌───────────────┐  │
│  │ MainWindow  │  │ HttpServer│  │ DevicesManager│  │
│  │ (tray UI)   │  │ :44333   │  │ (ADB monitor) │  │
│  └──────┬──────┘  └────┬─────┘  └───────┬───────┘  │
│         │              │                 │          │
│  ┌──────┴──────────────┴─────────────────┴───────┐  │
│  │              Device (per Android device)       │  │
│  │  - ADB commands (QProcess)                     │  │
│  │  - scrcpy process management                   │  │
│  │  - Launcher parsing                            │  │
│  └────────────────────────────────────────────────┘  │
└──────────────────────────┬──────────────────────────┘
                           │ HTTP (JSON)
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
│   ├── notificationhelper.{h,cpp} # Desktop notifications
│   ├── config.{h,cpp}      # QSettings configuration
│   ├── Defs.{h,cpp}        # Constants
│   ├── fup.pro             # qmake project file
│   ├── imgs.qrc            # Qt resources
│   ├── QSingleApp/         # Single-instance library
│   └── QAutostart/         # Autostart library
├── server/                 # Android companion app
│   ├── app/src/main/java/org/santech/fup/
│   │   ├── MainActivity.kt
│   │   ├── NotificationService.kt
│   │   ├── BroadcastReceiver.kt
│   │   ├── FeedBack.kt     # Retrofit HTTP client
│   │   ├── MsgHelper.kt    # Icon/launcher utilities
│   │   ├── Defs.kt
│   │   └── ui/theme/       # Compose theme
│   ├── build.gradle.kts    # Root Gradle (AGP 8.2.0, Kotlin 1.9.0)
│   └── app/build.gradle.kts # App module (compileSdk 34, minSdk 24)
├── docs/                   # Documentation
├── key/                    # Signing keys
└── CLAUDE.md               # This file
```

## Build Commands

### Desktop (Qt)
```bash
cd app
qmake fup.pro
make
# Output: fup.app (macOS) or fup (Linux/Windows)
```

### Android
```bash
cd server
./gradlew assembleDebug
# Output: app/build/outputs/apk/debug/app-debug.apk
```

### Run Tests
```bash
# Android unit tests
cd server && ./gradlew test

# Android instrumented tests
cd server && ./gradlew connectedAndroidTest
```

## HTTP API Contract

Desktop acts as HTTP server, Android as client.

| Method | Path | Direction | Description |
|--------|------|-----------|-------------|
| POST | `/notification` | Android → Desktop | Push notification data |
| POST | `/launchers` | Android → Desktop | Push launcher list |
| GET | `/launcher_icon/{pkg}` | Desktop → Android | Fetch app icon |
| GET | `/notifStatus` | Desktop → Android | Check notification permission |

Default port: `44333` (configurable via QSettings).

## Code Conventions

### C++ (Qt)
- Header guards: `#ifndef CLASSNAME_H`
- Slot naming: `someActionSlot()`
- Resource paths: `:/imgs/icon_name`
- Memory: Parent-child ownership, `deleteLater()` for QProcess
- Build: qmake, C++17, Qt 6.8

### Kotlin (Android)
- Compose UI with Material3
- Retrofit for HTTP client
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

- **macOS**: IOKit for USB monitoring, `.icns` icons, app bundle
- **Windows**: WMI for USB monitoring, `.ico` icons
- **Linux**: udev for USB monitoring, `.png` icons

## Important Files for Common Tasks

| Task | Files |
|------|-------|
| Add new device action | `app/Device.{h,cpp}`, `app/mainwindow.{h,cpp}` |
| Add HTTP endpoint | `app/server.{h,cpp}`, `server/.../FeedBack.kt` |
| Modify UI | `app/mainwindow.ui`, `server/.../MainActivity.kt` |
| Change config | `app/config.{h,cpp}`, `app/configdialog.{h,cpp}` |
| Notification logic | `app/notificationhelper.{h,cpp}`, `server/.../NotificationService.kt` |
| Launcher logic | `app/AppAdder.{h,cpp}`, `server/.../MsgHelper.kt` |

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
