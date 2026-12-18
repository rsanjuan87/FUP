# FUP Build Guide

FUP 1.1.0 (Android `versionName` 1.1.0, `versionCode` 2; desktop `VERSION = 1.1.0` in `app/FUP.pro`; macOS bundle id `org.santech.FUP`). Verified on the development machine: macOS, Qt 5.15 from Homebrew, scrcpy 5.1. Items marked "not verified" were read from configuration or are standard tooling behavior and were not run for this guide.

## Prerequisites

### Desktop (Qt/C++)
- Qt 5.15 from Homebrew: `brew install qt@5` (Qt 6 is not installed or used; the old Qt 6 lines were removed from `app/FUP.pro`)
- Qt modules used: Core, GUI, Widgets, Network, SVG and **WebSockets** (`QT += core gui svg network widgets websockets` in `app/FUP.pro`). QtWebSockets is part of `qt@5` and is needed for the command channel of contract v2 (`app/ws_command_server.cpp`)
- The build also uses `CONFIG += lrelease embed_translations`: `app/fup_en_US.ts` and `app/fup_es.ts` are compiled into the binary, so `lrelease` from the same Qt must be present (it ships with `qt@5`)
- C++17 compiler (Xcode command line tools on macOS)
- `qmake` from `qt@5`. It is keg-only, so it is not on `PATH`: use `$(brew --prefix qt@5)/bin/qmake` or add `$(brew --prefix qt@5)/bin` to `PATH`

### Runtime tools (the app expects them on the machine)
```bash
brew install scrcpy android-platform-tools
```
- `adb` from `android-platform-tools` and the official `scrcpy` (5.1 on the development machine). The app looks for them on `PATH` and in `/opt/homebrew/bin`, `/usr/local/bin`, `/usr/bin`. The old scrcpy fork is not needed.
- The paths can be overridden in the app settings ("Custom adb path", "Custom scrcpy path").
- The window opens an app with `scrcpy --new-display=... --start-app=+<package> -x`, so scrcpy must be a version that supports these options.

### Android (Kotlin)
- Android Studio or the Android SDK with API 34 (`compileSdk 34`)
- JDK 17 recommended (the Kotlin and Java target is 1.8)
- Gradle wrapper 8.2 (`server/gradle/wrapper`), Android Gradle Plugin 8.2.0, Kotlin 1.9.0
- `server/local.properties` with `sdk.dir` pointing at the SDK (not tracked)
- A writable `~/.gradle` (Gradle cache). In the sandboxed agent environment, `gradlew` and `adb` need the sandbox disabled to reach the cache, the network and the adb server.

## Desktop build

Use a shadow build directory outside the source tree: `app/` still holds old object files and a stale `Makefile`, and `.gitignore` excludes build output only partly.

### macOS
```bash
mkdir -p ~/build/fup && cd ~/build/fup
$(brew --prefix qt@5)/bin/qmake /path/to/FUP/app/FUP.pro
make -j"$(sysctl -n hw.ncpu)"
# Output: FUP.app in the build directory
```

`FUP.pro` sets `QMAKE_INFO_PLIST = info_mac.plist` and `QMAKE_TARGET_BUNDLE_PREFIX = org.santech` for macOS, so the bundle identifier is `org.santech.FUP`. The template registers the `fup://` URL scheme, which native launchers rely on. To ship a bundle with the Qt frameworks inside, use `tools/package_macos.sh` (see "macOS packaging").

### Desktop source files (since 1.1.0)

All of them are listed in `app/FUP.pro`:

| Area | Files |
|------|-------|
| Contract v2 | `ws_command_server.{h,cpp}` (WebSocket command channel), `pairing_auth.{h,cpp}` (token, constant-time compare, failure limiter) |
| Popups and calls | `notification_popup.{h,cpp}`, `call_popup.{h,cpp}`, `call_permission_dialog.{h,cpp}`, `device_status_widget.{h,cpp}`, `popup_style.{h,cpp}`, `popup_style_mac.cpp` (macOS only), `elided_text_label.{h,cpp}` |
| Windows and apps | `virtual_display_watcher.{h,cpp}` |
| Native launchers | `native_launcher_format.{h,cpp}`, `native_launcher_writer.{h,cpp}`, and one platform file chosen by `FUP.pro`: `native_launcher_writer_mac.cpp`, `native_launcher_writer_linux.cpp` or `native_launcher_writer_win.cpp` (the last one links `shell32`, `ole32`, `uuid`, `advapi32`) |
| Translations | `fup_en_US.ts`, `fup_es.ts` (the UI follows the system language) |

### Linux (not verified)
```bash
mkdir -p ~/build/fup && cd ~/build/fup
qmake /path/to/FUP/app/FUP.pro
make
# Output: FUP
```
The translation names in `FUP.pro` (`fup_en_US.ts`, `fup_es.ts`) now match the files on disk, so the old case-sensitivity problem on Linux is gone. The Linux native-launcher writer (`.desktop` files) compiles only on Linux and was not built or run here.

### Windows (not verified)
```bash
qmake path\to\FUP\app\FUP.pro
nmake  # or jom
```

## Android build

```bash
cd server
./gradlew assembleDebug
# Output: app/build/outputs/apk/debug/app-debug.apk
```

Release (signed only when the four signing values are present, see "Release signing"; otherwise unsigned):
```bash
cd server
./gradlew assembleRelease
# Output: app/build/outputs/apk/release/app-release-unsigned.apk (or app-release.apk when signed)
```
R8 minification and resource shrinking are enabled for release; keep rules are in `server/app/proguard-rules.pro`.

Version: `versionName "1.1.0"`, `versionCode 2` in `server/app/build.gradle.kts` (the first release was 1.0 / 1). Raise `versionCode` on every APK that has to replace an installed one.

#### Debug and release source sets

The app module has two extra source sets with the same class name `DebugTools`:

- `server/app/src/debug/` has `DebugTools.kt` and `TestActionReceiver.kt` plus a manifest that declares the (non-exported) receiver. It adds the broadcast action `debug_post_notification` and the test notification with "Mark read" and inline "Reply" actions. QA uses it to try notification actions without a real chat app.
- `server/app/src/release/` has a stub `DebugTools.kt` with the same API: no extra broadcast action, no action buttons on the test notification. The release APK contains none of the debug tooling.

`./gradlew assembleDebug` therefore includes the QA tools and `assembleRelease` does not.

### Install on a device
```bash
adb -s <serial> install -r server/app/build/outputs/apk/debug/app-debug.apk
```
On Xiaomi MIUI / HyperOS the install can fail with `INSTALL_FAILED_USER_RESTRICTED` until "Instalar vía USB" and "Depuración USB (ajustes de seguridad)" are enabled in the developer options. See the [user manual](user_manual.md).

## macOS deployment notes

- The bundle `FUP.app` is the thing to ship, because macOS routes `fup://` links to the app that registers the scheme through `Info.plist`.
- To run on a machine without Homebrew Qt, the Qt frameworks must be embedded. `tools/package_macos.sh` does this with `macdeployqt` and checks the result. QtWebSockets is linked (`QT += websockets`) and the script bundles it; the packaging agent verified the bundle on the development machine (frameworks and plugins present, no remaining Homebrew links, valid ad-hoc signature). Running the packaged app on a clean Mac without Homebrew was not tested here.
- Code signing and notarization are not set up (not verified, no configuration in the repository).
- Launched from Finder or the Dock, the app has a minimal `PATH`. The app compensates by also searching `/opt/homebrew/bin` and `/usr/local/bin` for `adb` and `scrcpy`; tools installed elsewhere must be set in the settings dialog.
- Native launchers are written to `~/Applications/FUP`, only when the user chooses the tray menu entry.
- The signing keystore must never be tracked. `.gitignore` excludes `/key`, `*.jks`, `*.keystore`, `*.p12` and `*.pfx`; check `git ls-files key` before a release (see the note under "Release signing": today it is not empty).

## Running tests

### Android unit tests
```bash
cd server
./gradlew test
```

### Android instrumented tests
```bash
cd server
./gradlew connectedAndroidTest
```
There is no desktop test target.

## Troubleshooting

### Desktop build fails
- `qmake` not found: use the full path from `brew --prefix qt@5`.
- Check the compiler supports C++17.
- Stale objects: build in an empty directory instead of `app/`.

### Android build fails
- Verify the SDK: `echo $ANDROID_HOME` and `server/local.properties`.
- Clean build: `./gradlew clean && ./gradlew assembleDebug`.

### adb not found
- `brew install android-platform-tools`, or set "Custom adb path" in the app settings.

### scrcpy not found or too old
- `brew install scrcpy` (official build) and check `scrcpy --version`. If it is installed outside the usual folders, set "Custom scrcpy path" in the settings.

## Release signing

`./gradlew assembleRelease` signs the APK only when all four settings below are present; otherwise it still builds `app-release-unsigned.apk`. Pass them as Gradle properties (`-P`, or `~/.gradle/gradle.properties`) or as environment variables. Never put them, or a keystore, in the repository.

| Name | Meaning |
|------|---------|
| `FUP_KEYSTORE` | Path to the keystore file (outside the repo) |
| `FUP_KEYSTORE_PASSWORD` | Keystore password |
| `FUP_KEY_ALIAS` | Key alias |
| `FUP_KEY_PASSWORD` | Key password |

```bash
cd server
FUP_KEYSTORE=$HOME/keys/fup.jks FUP_KEYSTORE_PASSWORD=... FUP_KEY_ALIAS=fup FUP_KEY_PASSWORD=... \
  ./gradlew assembleRelease
# Output: app/build/outputs/apk/release/app-release.apk
```
The file `key` in the repository root must not be used for signing. Note: `.gitignore` lists `/key`, but `git ls-files key` still shows that file as tracked (it was committed before the rule existed). Untracking it (`git rm --cached key`) and rotating it if it was ever used is a decision for the repository owner; this guide did not touch it.

## macOS packaging

```bash
# Build, bundle, sign ad hoc and check FUP.app in a scratch folder
tools/package_macos.sh /path/to/out_dir [/path/to/build_dir]

# Same, plus FUP.dmg
FUP_MAKE_DMG=1 tools/package_macos.sh /path/to/out_dir
```

`tools/package_macos.sh [OUT_DIR] [BUILD_DIR]` builds FUP in a shadow directory with Homebrew `qt@5` (override with `QT_PREFIX`), runs `macdeployqt`, signs ad hoc (`codesign --sign -`, no Developer ID, no notarization) and checks the bundle: required Qt frameworks and plugins present (QtWebSockets included), no remaining links to Homebrew paths (`otool -L`), `codesign --verify --deep --strict`, `plutil -lint`, the `fup` URL scheme and the bundle identifier. It adds `iconengines/libqsvgicon.dylib` by hand when `macdeployqt` leaves it out. It also adds `libsharpyuv.0.dylib` (found with `brew --prefix webp`, then `/opt/homebrew` and `/usr/local`) to `Contents/Frameworks` with a bundle-relative install name, because `macdeployqt` copies `libwebp` but not that dependency, and without it the `imageformats/libqwebp` plugin fails to load. After `macdeployqt` and before signing it removes what the app does not need, using explicit lists: the frameworks QtQml, QtQmlModels, QtQuick and QtVirtualKeyboard and the plugin folders `platforminputcontexts`, `virtualkeyboard` and `bearer` (FUP is a QtWidgets app with `QT += core gui svg network widgets websockets`; the QML and virtual keyboard frameworks only come in through an optional input context of the cocoa platform plugin). QtDBus and QtPrintSupport stay because `platforms/libqcocoa` links them. The script then fails if any Qt framework outside the allow list remains, or if any remaining binary still references a removed framework, or any `@rpath`, `@executable_path` or `@loader_path` reference of any Mach-O in the bundle does not resolve to an existing file inside it (the script prints each one; `@rpath` is resolved through the binary's own `LC_RPATH` entries). With these removals the bundle went from 47M to 34M and the dmg from 24M to 18M; the packaged binary was launched directly once with scratch `HOME`/`FUP_CACHE_DIR` and `QT_DEBUG_PLUGINS=1`, and `libqwebp` loaded without errors (sizes unchanged after adding libsharpyuv: 34M app, 18M dmg). `OUT_DIR` defaults to a new temporary folder that is printed at the end; the script refuses to build inside `app/`. Set `FUP_MAKE_DMG=1` to also create `FUP.dmg`. `FUP_BUNDLE_PREFIX` (default `org.santech`) sets the bundle identifier prefix, so the default identifier is `org.santech.FUP`. The script never opens the app or registers the `fup://` handler.

An ad-hoc signed app is not notarized: on another Mac, Gatekeeper will block it until the user allows it in System Settings, Privacy & Security.

## QA notes

- Use an emulator first (see the QA section of `docs/project_agents.md`). Leave the emulator open: do not run `adb emu kill`.
- The desktop reads and writes its settings (`~/.config/org.santech.FUP`, which holds the pairing tokens) through the `HOME` variable, so a QA run on macOS can be isolated with a scratch `HOME`. The cache folder is the exception: `QStandardPaths::CacheLocation` ignores `HOME` on macOS and stays `~/Library/Caches/FUP` (icons of the phones, per-app scrcpy links), so a QA run still touches the real cache unless `FUP_CACHE_DIR` is set. `FUP_CACHE_DIR` must be an absolute path without `..` (otherwise it is ignored); the cache is then `$FUP_CACHE_DIR/org.santech.fup/<sanitized deviceId>/`. Use it together with a scratch `HOME` for a fully isolated QA run.
- The call flow can be tried on the emulator with `adb emu gsm call|accept|cancel <number>`; real call audio and the grant of restricted permissions need a real phone.
