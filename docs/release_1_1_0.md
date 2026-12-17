# FUP 1.1.0 release checklist

Status: **not ready to publish.** The emulator and macOS paths of the contract-v2 work are verified; the desktop interface added afterwards (control center, Home, tools wizard, native notifications, wallpaper, FUP Desktop) has only been read, not run, and the items in section 2 block a public release. Changelog: [changelog_draft.md](changelog_draft.md). Contract: [api-contract.md](api-contract.md), [decisions_contract_v2.md](decisions_contract_v2.md).

Version bumps already applied in the working tree (uncommitted):

| Place | Value |
|-------|-------|
| `server/app/build.gradle.kts` | `versionCode = 2`, `versionName = "1.1.0"` |
| `app/FUP.pro` | `VERSION = 1.1.0` |
| macOS bundle id | `org.santech.FUP` (`QMAKE_TARGET_BUNDLE_PREFIX = org.santech` + target `FUP`) |
| Android application id | `org.santech.fup` (unchanged) |

## 1. Verified

Legend: "run" means executed and observed; "read" means only inspected.

| Area | Result | Evidence / environment |
|------|--------|------------------------|
| Desktop build, macOS | Builds with Qt 5.15 (Homebrew `qt@5`) | run, development machine |
| Pairing: token delivery, `POST /hello`, wrong/missing token | PASS | run, emulator Android 17 |
| WebSocket channel (`127.0.0.1:44334`), reconnect after failures | PASS | run, emulator |
| Launcher list and icons over HTTP (no `run-as`) | PASS | run, emulator |
| Notification keys, summaries/empties ignored | PASS | run, emulator |
| Security rules (token, `Host`, limits, `Origin` on WebSocket) | PASS | run, emulator |
| `dismiss` from the desktop | PASS | run, emulator |
| Calls: answer, hang up, reject (`adb emu gsm`) | PASS | run, emulator |
| Resilience (connection drops, restarts) | PASS | run, emulator |
| scrcpy `--new-display --start-app=+pkg -x` and `--no-vd-system-decorations` | PASS | run, emulator Android 17, scrcpy 5.1 |
| Call permission grant needs a `connect` broadcast afterwards | Fixed and re-tested | run, emulator |
| `.ts` files: 508 messages in each of `fup_en_US.ts` and `fup_es.ts`, none `unfinished` | Counted in the working tree (the first pass counted 121) | read; the UI was not run in Spanish to look for English leftovers |
| Packaging script `tools/package_macos.sh` | Exists; checks `app/tools_manifest.json` (valid for the Mac's architecture, embedded by `app/imgs.qrc`) and that the bundle holds no `adb`, `scrcpy` or `scrcpy-server`; builds, prunes unused Qt modules (QtQml, QtQmlModels, QtQuick, QtVirtualKeyboard, `platforminputcontexts`, `virtualkeyboard`, `bearer`), checks the `otool` closure and the ad-hoc signature; reported bundle about 34 MB, dmg about 18 MB | read; script run result as reported by the packaging pass, not re-run here. The stripped bundle was **not launched** by the packager [unverified] |
| Pairing state, Unpair and hello backoff (`unpairedByUser`, Legacy reachable, backoff 5/10/20/40/60 s, 4401/4404 schedule one hello) | Documented from code | read only [unverified at run time] |
| Second launch of FUP sends `show` and exits; `handleLaunchMessage` accepts only `show` or `fup://` | Documented from code | read only [unverified at run time] |
| Popups: fixed card heights and 8 px gap, empty reply blocked, stale-action fix, cleanup on device removal, `QPointer` animation guard | Documented from code | read only [unverified at run time] |
| Native launcher name collisions (macOS, Windows, Linux) | Documented from code; Windows and Linux never compiled | read only [unverified] |
| Android `src/debug` (`DebugTools`, `TestActionReceiver`, `debug_post_notification`) and `src/release` (stub) | Documented from code | read only [unverified: release APK contents not inspected] |
| QA isolation: `FUP_CACHE_DIR` | Documented from code (`Defs::localPath`) | read only [unverified at run time] |
| Window titles: main window `FUP`, settings dialog `Settings` (`Ajustes`) | Documented from code | read only [unverified at run time] |
| Control center as the main window (device sidebar, device panel, per-device settings dialog, rename, forget) | Documented from code | read only [unverified at run time] |
| Home (launchpad) of each device: four styles, Qt popup closing (outside click, Esc, opening an app) | Documented from code | read only [unverified at run time] |
| Tools wizard and downloads (SHA-256, HTTPS only, managed / custom / system resolution, 24 h update check) | Documented from code | read only; the downloads were not run against a published release |
| Per-device settings applied when opening a scrcpy window, showing notifications and calls, and reconnecting | Documented from code (`Device::runScrcpy`, `notificationRoute`, `CallPopup`) | read only; arguments not compared by a harness yet |
| Native macOS notifications (`UNUserNotificationCenter`: permission, actions, inline reply, dismiss) | Documented from code | read only; delivery from an ad hoc signed build may fail |
| `POST /wallpaper`, brand logo from `logoapi.sh`, device icon built from both | Documented from code and contract | read only [unverified at run time] |
| FUP Desktop and `launch_on_display` | Documented from code | read only [unverified at run time] |
| Call audio: `--audio-source=voice-call` on by default after the call goes ongoing | Documented from code | read only [unverified; no real phone] |
| macOS native launchers in `~/Applications/Apps de FUP/<device>/` and migration from `~/Applications/FUP` | Documented from code | read only; the earlier flat layout was the one verified on macOS |
| Dock lifecycle (Dock icon only while the control center is visible) | Documented from code | read only [unverified at run time] |
| Unit/instrumented Android tests | Not part of this pass | not run |

## 2. Not verified, and who must verify it

| # | Item | Why it blocks | Owner |
|---|------|---------------|-------|
| 1 | **Real phone with MIUI / HyperOS.** `adb install` fails with `INSTALL_FAILED_USER_RESTRICTED` until "Instalar vía USB" and "Depuración USB (ajustes de seguridad)" are enabled. Then verify: install, notification access, `pm grant` of the call permissions (`READ_CALL_LOG` is hard-restricted on Android 10+), real call ring/answer/reject, actions that open an activity from the listener, battery restrictions | Everything phone-side beyond the emulator is untested | **Project owner** (changes the setting), then `elena` |
| 2 | **Windows build and run** (including `native_launcher_writer_win.cpp`, popups, tray, `QtWebSockets` deployment) | Never compiled | `valeria` + `pablo`; test by owner on a Windows machine |
| 3 | **Linux build and run** (`native_launcher_writer_linux.cpp`, `.ts` file name case, tray, packaging) | Never compiled | `valeria` + `pablo`; test by owner |
| 4 | **macOS signing and notarization** with a Developer ID. The script only signs ad hoc, so Gatekeeper blocks the app on other Macs | Cannot be distributed to others cleanly | **Project owner** (Apple Developer account), `pablo` |
| 5 | **Release APK signed with a NEW keystore.** See the warning below | An APK signed with the leaked key is untrustworthy | **Project owner** (generates and stores it), `pablo` |
| 6 | **GitHub repository visibility** (public or private) and what the history contains | The tracked `key` file is in the history | **Project owner** |
| 7 | Run the **pruned** `macdeployqt` bundle (about 34 MB) on a Mac without Homebrew Qt: it was only checked statically (`otool` closure), never launched by the packager | Bundle completeness is only script-checked | `elena` |
| 8 | Listen-only call audio (`--audio-source=voice-call-downlink`) on a phone | Experimental feature, off by default | `elena` on a real phone |
| 9 | Native launchers: Launchpad/Spotlight open-from-link flow after a full install | Not re-run in this pass | `elena` |
| 10 | Android unit tests (`./gradlew test`) and a clean `assembleRelease` with R8 | Release R8 build not recorded | `valeria` / `pablo` |
| 11 | **Publish the tools release** (`fup-tools-5.1.1` in `rsanjuan87/scrcpy`, with `tools_manifest.json` as an asset) and check that every URL in `app/tools_manifest.json` answers (`FUP_TOOLS_CHECK_URLS=1 tools/package_macos.sh`). Without it a clean install cannot download `scrcpy` and the first run ends with missing tools. See `docs/tools_release.md` | The app depends on it at first launch | `pablo`, **Project owner** (publishes) |
| 12 | **Licence review of the fork release** (LGPL obligations for the scrcpy binaries FUP downloads) before making the release public | Open decision of the owner | **Project owner** |
| 13 | **Interactive checks of the new desktop interface** on a Mac with the user's FUP closed (the fixed ports 44333 and 44334 are shared): Home as a popup (closes on outside click, Esc, opening an app; no close button), Dock lifecycle, native notifications (permission, delivery, actions, inline reply), wallpaper and brand logo in the card and Home icons, call audio with `adb emu gsm call`, and every per-device setting changing the scrcpy arguments or the behavior | The whole interface was written without a manual pass | `elena` with the owner |
| 14 | **`scrcpy` download only exists for macOS Apple Silicon** in the embedded manifest. Intel macOS, Linux and Windows users must install scrcpy themselves and set its path, or the manifest has to gain those platforms | Affects who can use a clean install | `pablo`, **Project owner** |
| 15 | Two functions live in `DeviceCenter`, which nothing opens: changing a device icon by hand and creating or removing the Home launcher. Either wire the window into the interface or drop the dead code, and keep the manual in line | The manual states they are not available | `valeria` |

### Warning: the tracked `key` file

`git ls-files key` returns `key`: a PKCS#12 keystore is tracked in the repository, so it is in the Git history. `.gitignore` now excludes `/key` and common keystore extensions, but that does not remove it from history or from existing clones. Treat it as **compromised**:

- Do not sign any release with it. `docs/build-guide.md` already says so.
- Generate a new keystore outside the repository, keep a backup in a password manager or vault, and sign only through `FUP_KEYSTORE`, `FUP_KEYSTORE_PASSWORD`, `FUP_KEY_ALIAS`, `FUP_KEY_PASSWORD`.
- If earlier APKs were signed with the old key, Android will refuse to update them in place with an APK signed by the new key; users must uninstall first (the pairing token is lost anyway; the desktop re-pairs on connect). Which key signed earlier builds was not checked. 1.1.0 is a good moment to rotate.
- Decide with the owner whether to rewrite history (`git filter-repo`) before the repository becomes public. That is a destructive operation and needs an explicit decision; this document does not do it.

## 3. Release procedure

Follow the branch flow in `CLAUDE.md`: `feature/*` or `fix/*` to `dev` to `beta` to `main`. Never merge straight to `main`, never push to `main` from a feature branch.

1. **Commit the work** on `fix/remove-run-as` (the working tree has a large uncommitted set; the owner or the coordinator makes the commits). No AI attribution in messages. Check `git status` shows no unexpected files and that `.worktrees/` and `.swarm/` are not included.
2. **Check secrets:** `git ls-files key` should still list the old file until the owner decides on history; make sure no new keystore, password or `local.properties` is staged (`git diff --cached --stat`).
3. **Merge `fix/remove-run-as` into `dev`** (merge commit, as in previous history: `merge feature/... into dev`).
4. **Build and test from `dev`:**
   - Desktop: shadow directory, `$(brew --prefix qt@5)/bin/qmake /path/to/FUP/app/FUP.pro && make`.
   - Android debug: `cd server && ./gradlew assembleDebug`.
   - Emulator pass by `elena` against the checklist in section 1 (repeat after any change).
5. **Merge `dev` into `beta`.** Build the beta artifacts:
   - macOS: `FUP_MAKE_DMG=1 tools/package_macos.sh <out_dir>`.
   - APK: `cd server && FUP_KEYSTORE=... FUP_KEYSTORE_PASSWORD=... FUP_KEY_ALIAS=... FUP_KEY_PASSWORD=... ./gradlew assembleRelease` with the **new** keystore. Verify the signature (`apksigner verify --print-certs`) shows the new certificate.
6. **Beta testing** on a real phone (section 2, item 1) and, if available, Windows and Linux. Record results in a QA report; do not tick items that were only read.
7. **Notarize** the macOS app if a Developer ID exists (section 2, item 4); otherwise state "ad-hoc signed, right-click Open" in the release notes.
8. **Merge `beta` into `main`** only when the blockers in section 2 are resolved or explicitly accepted by the owner in writing in the release notes.
9. **Tag** `v1.1.0` on `main` and create the release with: the signed APK, the macOS `.dmg` or zipped `.app`, SHA-256 checksums, and the changelog. Convert `changelog_draft.md` into the final changelog (keep it in Spanish, the audience language) and remove the draft banner.
10. **Update docs** that still say "v2 draft" (`docs/api-contract.md`, `docs/user_manual.md` "próximamente" entries) so they match what shipped.
11. **Publish the tools release first** (section 2, item 11): the desktop downloads `adb`, `scrcpy` and the server on first run, so a build that goes out before the release exists cannot finish its setup. Run `FUP_TOOLS_CHECK_URLS=1 tools/package_macos.sh <out_dir>` right before shipping to prove every manifest URL answers.

## 4. Rollback and compatibility

| Pair | Behavior |
|------|----------|
| Desktop 1.1.0 + phone v1 APK | Works in **legacy mode**: no token, no `X-FUP-Contract`, no WebSocket. `authMode=warn` (default) logs the missing token and accepts. Notifications show as tray messages (no buttons), icons and launchers work. |
| Desktop v1 + phone 1.1.0 APK | The phone gets `404` on `/hello` and stays in legacy mode. No WebSocket is attempted. |
| Desktop 1.1.0 + phone 1.1.0 | Full v2: pairing, popups with actions, calls. |

Rollback options:

- **Desktop:** reinstall the previous `FUP.app`. The new settings (`pairing/*`, `ui/*`, `calls/*`) live in the same settings file and are ignored by the old build. Native launchers created by 1.1.0 live in `~/Applications/Apps de FUP/<device>/` and use `fup://` links that an old build does not register (not verified); remove them first with "Quitar todos los lanzadores" (an old build looks for its launchers in `~/Applications/FUP` only, so it will not remove them). The settings groups added after the first draft (`[deviceSettings]`, `[launchpad]`, `tools/*`, `ui/*`) are ignored by the old build.
- **Phone:** `adb install -r` of the previous APK works only if it was signed with the same key as the installed one. Mixing the old (leaked) key and the new key requires an uninstall first.
- A sticky per-device "v2 seen" flag stops a device that has authenticated once from silently falling back to unauthenticated requests. If a user needs to go back, "Unpair" in the status widget clears it (the code sends the `unpair` broadcast, then removes the `pairing/<serial>` settings group; this path was not exercised for rollback).
- **Plan for `authMode`:** 1.1.0 ships `warn`. A later release flips the default to `enforce` (decision step 5 in `decisions_contract_v2.md`) once phones with the v2 APK are the norm. Old APKs then get `401` and the tray shows "update the phone app". Do not flip it in 1.1.0.

## 5. Known limitations (state them in the release notes)

- **Two-way call audio is not possible.** Android does not let an app inject audio into a cellular call and scrcpy has no desktop-to-phone audio path. Only experimental listen-only audio exists, off by default.
- **No buttons on tray-message notifications.** When the popup path is unavailable (WebSocket down, legacy phone, unsupported system), `QSystemTrayIcon::showMessage` cannot show action buttons or a reply field.
- **macOS Focus / Do Not Disturb cannot be read** by Qt, so popups ignore it; "Pause notification popups" is the workaround.
- Windows and Linux are untested; native launchers on those platforms are new code.
- The desktop re-creates `adb reverse` only when a device connects; if the reverse is dropped while connected, the phone stops reaching the desktop until reconnect (see backlog B5).
- Real-phone behavior of restricted call permissions and scrcpy call capture is unknown. Call audio from the phone plays on the computer by default (`voice-call`, listen only); there is no way to speak from the computer.
- **Network connections of the desktop** (say so in the release notes): downloads from `dl.google.com` and `github.com/rsanjuan87/scrcpy`, the update check against GitHub (at most once per 24 h, can be switched off), and the brand logo from `logoapi.sh` (one request per brand; it tells that service which brand of phone is in use). The phone app talks only to the desktop through `adb`.
- The device icon cannot be changed by hand and the Home launcher cannot be created or removed from the interface (section 2, item 15).
- The `scrcpy` download exists only for macOS Apple Silicon (section 2, item 14).
- Call waiting and several simultaneous calls are not handled (one active call per device is assumed).
