# Global settings

`Settings...` (`ConfigDialog`, `app/configdialog.{h,cpp}`) holds what applies to every phone. A phone can
override most of the window, video, notification and connection options in the control center, where each
override list starts with "Same as global settings" (`docs/design_control_center.md`).

The dialog is built in code (no `.ui` file), in four pages that go from what everybody touches to what almost
nobody does. Nothing is stored until OK: the dialog edits its own copy of `Config` and Cancel drops it.

| Page | Group | Setting | Key |
| --- | --- | --- | --- |
| General | Startup | Start FUP when I sign in to the computer | OS entry (see below) |
| | | Start hidden in the system tray | `--background` in that entry |
| | Phones | Keep phones connected over Wi-Fi after USB or adb disconnects | `wifi/autoLink` |
| | Tools | Check tools... (opens the setup wizard), check for tool updates automatically | `checkUpdates` |
| Notifications | Notifications | Notification style (popup or system), sound, macOS permission | `ui/notificationStyle`, `ui/notificationSound` |
| | Popup cards | Appearance (skin), position, reduce motion | `ui/notificationSkin`, `ui/popupCorner`, `ui/reducedMotion` |
| | One-time codes | Copy codes automatically, update detection rules online | `ui/otpAutoCopy`, `otp/remoteRules` |
| | Calls | Listen (experimental) | `calls/listenExperimental` |
| Windows | Phone apps | Coherence mode, video in windows | `coherenceMode`, `renderMode` |
| | Default window size | Custom width x height (stored with a leading `!` while off) | `customScreenSize` |
| Advanced | Tool paths | Custom adb, scrcpy and scrcpy-server (leading `!` = off) | `adbPath`, `scrcpyPath`, `scrcpyServerPath` |

Rules the page follows:

- Group boxes have a title, controls use sentence case, and every option that has a per-phone override says so
  in a line at the bottom of its page.
- A tool path is only written when it changed, so an untouched value keeps exactly what was stored.
- Every text goes through `tr()` with an id, in `fup_en_US.ts` and `fup_es.ts`.

## Start with the system

`QAutostart` (`app/QAutostart`) writes the entry only on OK, and the entry is the source of truth (the checkboxes
read it when the dialog opens). It runs the current executable and, when "hidden" is on, adds `--background`,
which makes FUP start without opening the control center (`main.cpp`).

| System | Entry |
| --- | --- |
| Windows | value `FUP` in `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`, the path quoted |
| macOS | LaunchAgent `~/Library/LaunchAgents/org.santech.fup.autostart.plist` (`RunAtLoad`, session type Aqua) |
| Linux | XDG autostart `~/.config/autostart/org.santech.FUP.desktop` (GNOME, KDE, Xfce...); inside an AppImage the `APPIMAGE` path is used, because the mount changes on every run |

The entry is rewritten on every OK while the option is on, so it follows the app when it moves. Hidden start
needs a system tray (some GNOME setups have none; the window can still be opened by starting FUP again).

## Checking the pages

`FUP_SKIN_SNAPSHOT_DIR=<absolute dir> FUP.app/Contents/MacOS/FUP` also writes `settings_1.png` to
`settings_4.png`, one per page (see `docs/notification_skins.md`).

## Dialogs never get lost (ModalGuard)

FUP lives in the tray, so a modal dialog could open behind another program's window and, since it blocks the rest
of FUP, there was no way to reach it. `ModalGuard` (`app/modal_guard.{h,cpp}`) installs an application event filter:
every modal dialog is brought to the front and activated when shown, kept in the floating level (macOS) or topmost
(Windows) while FUP is not the active application (the system resets it then), and raised again when the Dock icon,
the tray icon, a second launch or the tray item "Bring dialogs to front" is used. On macOS it also joins every Space
and shows over full-screen apps.

## Native message boxes (`app/native_dialogs.{h,cpp}`)

The call sites keep building a normal `QMessageBox`; `native_dialogs::exec()` / `open()` show it with the system's
own box and answer the Qt box as if the user had clicked: `NSAlert` on macOS (rounded alert with the app icon,
full-width buttons, default first, Esc on the cancel button), `TaskDialogIndirect` on Windows (comctl32 v6, looked up
at run time; the Qt box is the fallback), and the Qt box on Linux, which the desktop's GTK/KDE platform theme draws.
Settings > General > Appearance > "Dialog style" (`ui/dialogStyle`, `native` by default, `fup` for the Qt box).
`FUP_DIALOG_STYLE=native|fup` overrides it for QA. The onboarding keeps its own FUP look.

## Last device of the control center

Choosing a phone in the control center saves it (`ui/lastDevice`). `MainWindow::preferredDeviceId()` decides what
the control center shows: the phone chosen in this run, else the last one when it is still known, else the current
one, so reopening FUP (or its window) lands on the phone the user was looking at, not always the first.

# Native look of the settings windows

Global settings and the device settings (control center) use `PreferencesTabWidget` (`app/preferences_tabs.{h,cpp}`):
an icon-over-label tab bar like the macOS preferences windows (SF Symbols via `mac_effects::symbolImage`, accent on the
selected tab) and flat groups (bold title and a divider instead of a box).

# FUP updates

Settings > General > Updates: **Check for FUP updates automatically** (`updates/appAuto`, on by default) and a
**Check for updates** button. The automatic check runs about 30 s after start, at most once a day (`updates/appLastCheck`),
against the GitHub latest release; it is silent unless a newer version exists (then a tray notification opens the release page).

# Coherence mode per device

Control center > device settings > Display and audio > Phone apps: **Coherence mode** = Same as global settings / On / Off
(`deviceSetting "coherence"`, `Config::coherenceEnabled(deviceId)`). Window launching, the exit watcher, notification opening
and the audio default of a phone use that value, not the global one. "Size per app" shows a line of text while empty.

# Per-app settings

Right-click an app in the control center > **Settings...** (`app/app_settings_dialog.{h,cpp}`): custom window size,
density (DPI) and "open on the mirrored phone screen instead of its own window". Stored in the device settings
(`dpi.app.<pkg>`, `phoneScreen.<pkg>`, size via `setScreenSize4Pkg`); they apply the next time the app opens.

# Onboarding look

With the "System" dialog style on macOS the onboarding uses the look of a system alert (translucent rounded card, neutral
buttons, the system accent for the main one, system shadow), like the message boxes and the install window. With the "FUP"
style, and on Windows and Linux, it keeps its own blue look.
