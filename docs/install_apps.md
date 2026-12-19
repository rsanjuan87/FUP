# Install .apk and .aab files

FUP installs `.apk` and `.aab` files on a connected phone from the right-click menu of the file manager, with
"Open With", from the command line, or by dropping the file on the FUP icon.

## Flow

1. Entry point: a second launch of FUP with the file paths as arguments (the right-click entries run exactly
   that), a macOS open-file event, or `FUP <file.apk> ...`. A running FUP receives them through the
   single-instance layer (`Application::installMessage`, `installRequested`); a cold start installs after the
   phones had time to be listed. Only existing `.apk` / `.aab` paths go on (at most 50, message under 64 KB).
2. `MainWindow::installFiles()` collects the phones adb can reach (`Device::online()`, with adb, not a
   Wi-Fi-only phone):
   - none: a message says to connect one;
   - one: installs at once, or asks "Install X on Y?" (Settings > General > "With one phone connected");
   - several: `device_picker` opens at the pointer and asks which one (Settings > "Phone menu": list or icons).
3. The files are queued and installed one at a time (`ApkInstaller`). `InstallProgressDialog` opens by itself (also
   when FUP's window is hidden) with one row per file: waiting, installing (busy bar), installed (green) or failed
   (red, the reason in plain words and the raw `INSTALL_*` code: signature mismatch, downgrade, storage, "Install
   via USB" on Xiaomi, wrong ABI...). It closes by itself 4 seconds after everything went well; a failure stays until
   it is closed. A tray / status message is sent as well.

## ApkInstaller

- `.apk`: `adb -s <serial> install -r -t <file>` (keeps the app's data; allows debug builds).
- `.aab`: `bundletool build-apks --mode=universal`, then `bundletool install-apks --device-id=<serial>`. It needs
  `bundletool` (found on the PATH or in the usual folders, for example `brew install bundletool`) and Java. The
  universal set is signed with `~/.android/debug.keystore` when it exists. Without bundletool the dialog says so.
- A temporary folder holds the generated `.apks` and goes away afterwards. Each install has a 10 minute limit.

## Phone picker

`app/device_picker.{h,cpp}`: a plain menu ("list") or a popup with a grid of device icons ("icons"), both showing
the name and how the phone is connected (USB or Wi-Fi). The setting is `install/pickerMode`; the one-phone
behavior no longer exists: FUP always asks where to install, even with a single phone. `FUP_PICKER_PREVIEW=list|icons` shows a sample.

## Right-click entries (`app/file_integration.{h,cpp}`)

Settings > General > "Add 'Install on Android with FUP' to the right-click menu". Every entry runs the current FUP
executable with the selected files; nothing needs administrator rights. They are rewritten on every OK while the
option is on, so they follow the app when it moves.

| System | Entry |
| --- | --- |
| macOS | Quick Action `~/Library/Services/Install on Android with FUP.workflow` (Finder, right-click, Quick Actions). The type list comes from the system (`UTTypeCreatePreferredIdentifierForTag`) plus FUP's exported types `org.santech.fup.apk` / `.aab` (`info_mac.plist`). FUP also declares both as document types, so "Open With > FUP" works. |
| Windows | shell verb `FUPInstall` under `HKCU\Software\Classes\SystemFileAssociations\.apk` and `.aab`, written with `reg.exe`; one launch for all selected files (Windows 11: "Show more options") |
| Linux | "Open With" desktop entry and a MIME type for `.aab`; KDE Plasma service menu (Plasma 5 and 6 folders); Nemo action limited to the two extensions; Nautilus script under Scripts (GNOME Files has no per-type entries) |

## What is verified

macOS: the Quick Action files are valid property lists and the system lists the service; the install path was run
end to end through a second launch. Windows and Linux entries are written by code that was not run on those
systems.

# Manage an app on the phone

The context menu of an app icon (right-click in the control center grid and in the Home window) has four more
entries, after "Copy fup:// link": **Force stop**, **Clear cache**, **Clear data...** and **Uninstall...**
(`MainWindow::phoneAppAction`, `app/phone_app_actions.{h,cpp}`). They need a phone connected with adb; for a phone
reached only over Wi-Fi they are off with a tooltip.

| Entry | Command | Asks first |
| --- | --- | --- |
| Force stop | `adb shell am force-stop <package>` | no |
| Clear cache | `adb shell pm clear --cache-only <package>` | no |
| Clear data | `adb shell pm clear <package>` | yes (cannot be undone) |
| Uninstall | `adb shell pm uninstall <package>` | yes |

- The package id is validated (`PhoneAppActions::isValidPackage`) and passed as an argument, never built into a shell string.
- The open window of the app (if any) is closed first, except for "Clear cache".
- "Clear cache" needs Android 10 or newer, and some phones accept the command and never answer: after 20 seconds
  the action stops and says the phone cannot clear the cache of a single app, pointing to "Clear data" or the
  phone's own app settings. The other actions have a 60 second limit.
- After an uninstall the app list is refreshed. Errors show in plain words (protected or system app, restricted
  phone) with the raw `DELETE_FAILED_*` code kept in the log line `phone app action finished`.
- `FUP_PHONE_ACTION="<device id>:<package>:<action>"` runs an action 25 seconds after start (development aid).

# One FUP per user

The single-instance key (`app/main.cpp`) does not include the path of the executable
(`Mode::User | Mode::ExcludeAppPath`). Before, `dist/FUP.app`, a build folder or any entry that stored another
path (right-click action, native launcher, autostart) counted as a different app and started a second FUP that
fought the first for the ports. Now every copy forwards its files, `fup://` links or "show" request to the
running one and exits. `FUP_INSTANCE_ID=<name>` gives a test run its own instance and settings (QA only).

# "Open With" and a single FUP.app

- A file opened with FUP before its window exists (Finder "Open With" starting FUP cold) is kept by
  `Application` and delivered by `setInstallReady()` after 6 seconds, once the phones have been listed. Before,
  the event arrived with nobody connected to it and the install was lost.
- Only one `FUP.app` may be registered with LaunchServices, or "Open With", `fup://` links and the Quick Action
  can start another copy. `tools/package_macos.sh` forgets every other copy with FUP's bundle id (and the old
  `com.yourcompany.FUP` test bundles) and deletes its own scratch build, so `dist/FUP.app` is the only one.
  Do not open `~/build/fup/FUP.app`: it is a development build and is not registered.

# File type icons and the menu permission

- `.apk` and `.aab` have their own document icons (green APK, blue AAB): `app/imgs/file_types/fup_apk.icns` and
  `fup_aab.icns`, drawn by `tools/make_file_icons.swift` and referenced by the exported types and the document
  types of `info_mac.plist`; on Linux the PNGs are installed as the icons of the two MIME types. (The folder is
  not called `file_icons` because `.gitignore` ignores `*Icon?`.)
- Onboarding has a page for the right-click entry (`FileMenuPage`, only where the system has one) and Settings
  shows its real state with "Request the menu entry again". On macOS the state is read from `pbs`
  (`NSServicesStatus`): a Quick Action the user switched off in System Settings > Extensions > Finder is reported
  as off, with a button that opens that pane. Requesting again rewrites the Quick Action, switches it on and
  refreshes the system list.

# Install progress in two stages

`.apk` files are installed in two real stages (`ApkInstaller::progress`): the file is sent to the phone with
`adb push` to a private name under `/data/local/tmp` (the percentage comes from polling the size of that copy, since
`adb push` reports nothing through a pipe) and then installed with `adb shell pm install -r -t`; the copy is removed
at the end whatever the result. The progress window shows "Sending to the phone... N %" with a determinate bar, then
"Installing on the phone..." with a sliding bar; an `.aab` shows "Preparing the bundle..." then the install. A full
phone is reported as such (`INSTALL_FAILED_INSUFFICIENT_STORAGE`). The bar is drawn by FUP (`ProgressStrip`) because the
macOS style draws nothing for a bar that thin.

# Failures: readable reason and "View details"

A failed install shows the line of the tool's output that names the problem (a Java stack trace ends in
"... 13 more", which says nothing, so `Failure [...]`, `INSTALL_*` and the first `...Exception` line win, with the line
after a trailing ":" appended). Every failed row has **View details** (the full output, selectable, monospace) and
**Copy** (code + output) so it can be pasted into a report. `ApkInstaller::Result::detail` carries the output.

On macOS the progress window uses the look of a system alert: no title bar, rounded translucent card with the FUP
icon, bold headline and a full-width "Close" button (Settings > Appearance > Dialog style "System"). Windows and Linux
keep the native window frame. The start-up splash (`app/startup_splash.{h,cpp}`) shows "Starting... / Loading the
window... / Looking for devices..." on a cold start only (never with `--background`, never in a second launch;
`FUP_NO_SPLASH=1` turns it off).

# Device maintenance (control center toolbar)

Toolbar and Device menu: **Clear cache** (`pm trim-caches`, reports MB freed), **Clear temporary folder** (empties
`/data/local/tmp`, asks first) and **Wipe emulator** (emulators only: `adb emu kill` then `emulator -avd <name> -wipe-data`,
strong confirmation). Code: `app/device_maintenance.{h,cpp}`, `MainWindow::runMaintenance`.

# Install launches show only dialogs

A launch that carries .apk/.aab files (cold start, second launch, Finder "Open With") never shows the control center
or the splash: only the install dialogs appear (`Application::installInProgress`). Device toolbar actions (casting,
audio, notifications, Home, settings, clear cache/tmp, wipe) are disabled while the selected device is disconnected.

Device actions start disabled and are enabled only after a check of the selected device (`adb -s <id> get-state` =
`device`, `MainWindow::deviceVerified`); selecting another device, or one that went offline and came back, repeats it.

Toolbar order of the device actions: Home (launchpad) first, then casting, audio, notifications, clear cache,
clear tmp, **Restart** (`adb reboot`, confirmation) and **Wipe** (red trash symbol, emulators only).

# Always ask where to install

FUP always shows the picker (list or icons), even with a single phone reachable over adb. Right after FUP starts, the install waits up to
5 s for phones that are known but not yet back online (`MainWindow::installFilesWhenSettled`), so a slow-to-appear second phone
is not skipped. Phones reachable only over FUP Wi-Fi are not install targets.

# Phones without adb, and bundles

The picker also lists phones linked only over FUP Wi-Fi. Choosing one sends the .apk over Wi-Fi and the phone installs it
(see "Install over Wi-Fi" in `docs/api-contract.md`). An .aab is built for the connected phone only (`bundletool build-apks
--connected-device`: its CPU, density, languages; not a universal APK) and needs adb.
