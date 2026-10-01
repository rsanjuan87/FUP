# FUP Architecture

## Overview

FUP (FakeYourPhone) is a cross-platform phone-mirroring application inspired by Apple's Continuity. It unifies Android and desktop by mirroring notifications and launching phone apps on the desktop via scrcpy virtual displays.

## System Components

### Desktop Application (Qt/C++)

| Component | File | Purpose |
|-----------|------|---------|
| Application | `app/application.{h,cpp}` | Single-instance app, system tray |
| MainWindow | `app/mainwindow.{h,cpp,ui}` | Tray UI, device list, app launcher grid |
| HttpServer | `app/server.{h,cpp}` | HTTP server (port 44333) for Android communication |
| Device | `app/Device.{h,cpp}` | Android device model, ADB commands, scrcpy management |
| DevicesManager | `app/devicesmanager.{h,cpp}` | Device discovery, USB monitoring |
| AppAdder | `app/AppAdder.{h,cpp}` | Launcher discovery, icon management |
| NotificationHelper | `app/notificationhelper.{h,cpp}` | Desktop notification display |
| Config | `app/config.{h,cpp}` | QSettings configuration |
| Defs | `app/Defs.{h,cpp}` | Constants and definitions |

### Android Application (Kotlin)

| Component | File | Purpose |
|-----------|------|---------|
| MainActivity | `server/.../MainActivity.kt` | Entry point, Compose UI |
| NotificationService | `server/.../NotificationService.kt` | NotificationListenerService |
| BroadcastReceiver | `server/.../BroadcastReceiver.kt` | ADB command handler |
| FeedBack | `server/.../FeedBack.kt` | Retrofit HTTP client |
| MsgHelper | `server/.../MsgHelper.kt` | Icon extraction, launcher queries |
| Defs | `server/.../Defs.kt` | Constants |

## Data Flow

### Notification Pipeline
```
Android App → NotificationListenerService → FeedBack.kt (Retrofit)
    → HTTP POST /notification → HttpServer (Qt) → NotificationHelper → Desktop Notification
```

### Launcher Sync
```
Android App → BroadcastReceiver (ADB command) → MsgHelper (query launchers)
    → FeedBack.kt (Retrofit) → HTTP POST /launchers → HttpServer (Qt) → AppAdder → UI Grid
```

### Screen Mirroring
```
User clicks app → MainWindow → Device::runScrcpy() → QProcess scrcpy
    → Virtual display on Android → scrcpy window on desktop
```

### Icon Fetching
```
MainWindow needs icon → HTTP GET /launcher_icon/{pkg} → Android FeedBack
    → MsgHelper (extract icon) → PNG response → Desktop caches icon
```

## Communication Protocol

### HTTP Server (Desktop)
- **Port**: 44333 (configurable via QSettings)
- **Protocol**: HTTP/1.1 with JSON payloads
- **Endpoints**: See `docs/api-contract.md`

### ADB Communication
- **Device → Desktop**: HTTP over ADB reverse port forwarding
- **Desktop → Device**: ADB shell commands via QProcess
- **Port Forwarding**: `adb reverse tcp:44333 tcp:44333`

### scrcpy Integration
- One scrcpy process per app/screen
- Managed via `QMap<QString, QProcess*>`
- Custom parameters for different mirror modes
- Virtual display support for per-app windows

## Platform-Specific Implementations

### macOS
- USB Monitoring: IOKit framework
- Icons: `.icns` format
- App Bundle: `fup.app` with proper signing
- Dock Integration: Custom Application class

### Windows
- USB Monitoring: WMI
- Icons: `.ico` format
- Executable: `fup.exe`

### Linux
- USB Monitoring: udev
- Icons: `.png` format
- Executable: `fup`

## Security Considerations
- HTTP server binds to localhost only
- ADB communication requires USB debugging authorization
- Notification access requires explicit user permission
- No remote access or cloud dependencies
