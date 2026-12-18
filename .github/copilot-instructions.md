# FUP (FakeYourPhone) — Copilot Instructions

## Project Summary
FUP is a cross-platform unification project inspired by Apple's Continuity. It bridges Android and desktop by mirroring phone notifications to the desktop and launching Android apps on the desktop via scrcpy with virtual displays. Similar to Microsoft's "Your Phone" but with deeper integration through virtual desktops.

## Architecture

### Main Components
- **MainWindow**: System tray application with device management UI
- **Device**: Represents connected Android devices, manages scrcpy processes and ADB communication
- **DevicesManager**: Handles device discovery, connection lifecycle, and USB monitoring
- **HttpServer**: Local HTTP server (configurable port) for Android APK communication
- **AppAdder**: Threaded launcher discovery and icon management
- **NotificationHelper**: Android notification parsing and desktop display

### Data Flow
1. **Device Detection**: Platform-specific USB monitoring (macOS IOKit, Windows WMI, Linux udev)
2. **ADB Communication**: Shell commands via QProcess for device interaction
3. **Screen Mirroring**: scrcpy processes spawned per app/screen with custom parameters
4. **Launcher Sync**: JSON data exchange via HTTP server for app lists and icons
5. **Notification Pipeline**: Android APK → HTTP POST → Desktop notification display

### Key Dependencies
- **scrcpy**: Modified fork with `main` branch for per-app windows
- **ADB**: Android Debug Bridge for device communication
- **Qt Libraries**: Core, Widgets, Network, SVG for UI and system integration

## Development Patterns

### Device Management
```cpp
// Always check device connection state before operations
if (device->nulled()) {
    throw DeviceDisconectedException();
}

// Use device-specific screen management
QString screenId = device->screenId(packageId);
device->runScrcpy(packageId, title, params, screenSize);
```

### ADB Command Pattern
```cpp
// Standard ADB execution with callback
void requestAction(QString action, std::function<void(QProcess*)> onFinished) {
    QProcess *adb = new QProcess();
    // Configure and run ADB command
    connect(adb, QOverload<int>::of(&QProcess::finished), [=]() {
        if (onFinished) onFinished(adb);
        adb->deleteLater();
    });
}
```

### HTTP Server Endpoints
- `POST /notification` — Notification data from Android
- `POST /launchers` — App launcher list with metadata
- `GET /launcher_icon/{pkg}` — App icon retrieval
- `GET /notifStatus` — Notification access permission check

### Screen Mirroring Actions
- `ActionMainScreen`: Full device mirroring
- `ActionVirtualDesktop`: Virtual screen for apps
- `ActionAudio`: Audio-only streaming

## Build System

### Qt Project Structure
- **Main**: `app/fup.pro` — Primary Qt project file
- **Legacy**: `app.old/` — Previous version (reference only)
- **Resources**: `app/imgs.qrc` — UI icons and assets
- **Third-party**: `QSingleApp/`, `QAutostart/` — Bundled libraries

### Build Configuration
```bash
# Standard Qt build
qmake fup.pro
make

# macOS app bundle
make install  # Creates fup.app
```

### Android Server Component
- **Location**: `server/` — Gradle-based Android project
- **Purpose**: Companion APK for device-side communication
- **Build**: Standard Android Studio/Gradle workflow

## Platform-Specific

### macOS Integration
- IOKit framework for USB device monitoring
- App bundle creation with proper icons (`icon_mac.icns`)
- Dock interaction support via custom Application class

### Cross-Platform Considerations
- USB monitoring varies by platform (IOKit/WMI/udev)
- Icon handling differs (`.icns` vs `.ico` vs `.png`)
- Path separators and executable locations

## Common Workflows

### Adding New Device Features
1. Extend `Device` class with new ADB commands
2. Add corresponding UI actions in `MainWindow`
3. Update HTTP server endpoints if Android communication needed
4. Test on all supported platforms

### Scrcpy Integration
- Each app/screen gets separate scrcpy process
- Process management via `QMap<QString, QProcess*>`
- Custom parameters for different mirroring modes
- Window focus/elevation management for seamless UX

### Icon Management
- Icons stored locally in device-specific directories
- Size validation and on-demand downloading
- PNG format with configurable dimensions

## Testing & Debugging

### ADB Debugging
```cpp
// Enable ADB debug logging
qDebug() << "ADB Command:" << adbPath << arguments;
```

### Device Connection Issues
- Verify USB debugging is enabled on Android
- Check ADB path in config
- Monitor device manager logs for connection events

### Scrcpy Troubleshooting
- Ensure scrcpy binary is accessible in PATH or configured path
- Verify virtual screen support on Android device
- Monitor process exit codes for failure reasons

## Configuration Management
- Settings stored via Qt QSettings
- Device-specific preferences maintained
- ADB and scrcpy paths configurable via UI

## Code Conventions
- Header guards: `#ifndef CLASSNAME_H`
- Signal/slot naming: `someActionSlot()` for slots
- Resource paths: `:/imgs/icon_name` for embedded resources
- Memory management: Parent-child ownership, explicit `deleteLater()` for processes
