# FUP backlog

Prioritized after 1.1.0. P0 = blocks or directly follows the 1.1.0 release, P1 = next release, P2 = later. Owners follow `CLAUDE.md` (`valeria` client code, `lucia` contract, `pablo` build and release, `elena` QA, `carmen` docs, `diego` translations, `tomas` design). Release context: [release_1_1_0.md](release_1_1_0.md).

Summary

| ID | Item | Priority |
|----|------|----------|
| B1 | Real-phone test pass (MIUI / HyperOS) | P0 |
| B2 | Windows and Linux build and real testing | P0 |
| B3 | macOS Developer ID signing and notarization | P0 |
| B4 | Flip `authMode` to `enforce` | P1 |
| B5 | Reconnect when `adb reverse` is dropped | P1 |
| B6 | "Re-pair" tray action and token rotation | P1 |
| B7 | "Clear cache" check and old cache location | P1 |
| B10 | More languages through Qt `.ts` | P2 |
| B11 | Continuous integration | P1 |
| B12 | Wireless adb pairing (BLE / Wi-Fi) | P2 |
| B13 | Free window dragging in FUP Desktop (workaround) | P2 |

## B1. Real-phone test pass (P0)

Context: only the emulator (Android 17) was tested. A Xiaomi phone is blocked by `INSTALL_FAILED_USER_RESTRICTED` until the owner enables "Instalar vía USB" and "Depuración USB (ajustes de seguridad)".

Acceptance criteria:
- The APK installs with `adb -s <serial> install -r` on a real phone with no workaround.
- Notification access is granted and notifications appear on the desktop with the right icon.
- `pm grant` of `READ_PHONE_STATE`, `READ_CALL_LOG`, `READ_CONTACTS`, `ANSWER_PHONE_CALLS` either succeeds or the result is documented with the Android version; the user manual says what to do if it fails.
- A real incoming call shows number and name, and answer / reject / hang up from the desktop work.
- An action that opens an activity and one that only sends a broadcast both run from the desktop popup.
- The experimental listen option either carries audible call audio or is documented as not working on that model; decision to keep or remove it is recorded.
- Behavior with aggressive battery saving documented (does the service survive, does the WebSocket reconnect).
- A QA report with PASS/FAIL/BLOCKED per case, phone model and Android version.

Owner: project owner (setting), `elena` (pass).

## B2. Windows and Linux build and real testing (P0)

Context: `native_launcher_writer_win.cpp` and `native_launcher_writer_linux.cpp` exist but were never compiled or run. Popups, tray, `QtWebSockets` deployment and USB monitoring are unverified there.

Acceptance criteria:
- `qmake` + build succeeds on Windows (MSVC or MinGW with Qt 5.15) and on a mainstream Linux distribution; build steps are added to `docs/build-guide.md`.
- Tray, device detection, scrcpy windows, popups and call panel run on both.
- Native launchers can be created, opened and removed on both; removal touches only what FUP created.
- Popup default corner and "Do Not Disturb" behavior on Windows match the design (`design_notifications_calls.md`).
- Packaging produces a runnable artifact (installer or archive) with the Qt libraries it needs.
- Anything that does not work is listed under known limitations, not hidden.

Owner: `valeria`, `pablo`; owner tests on the machines.

## B3. macOS Developer ID signing and notarization (P0)

Context: `tools/package_macos.sh` signs ad hoc. Other Macs show a Gatekeeper block.

Acceptance criteria:
- The app is signed with a Developer ID Application certificate with the hardened runtime, and notarized and stapled (`xcrun notarytool`, `stapler`).
- `spctl --assess --type execute` accepts the app on a Mac that did not build it.
- The `fup://` handler still works after notarization.
- The pruned bundle (about 34 MB, unused Qt modules removed by `package_macos.sh`) is launched on a Mac without Homebrew Qt: start, tray, popup, scrcpy window and a `fup://` link. Until then it is only statically checked (`otool` closure).
- Secrets (certificate, app-specific password) are never in the repository; the script reads them from the environment or keychain.
- Steps are in `docs/build-guide.md`.

Owner: project owner (Apple Developer account), `pablo`. Blocked until an account exists.

## B4. Flip `authMode` to `enforce` (P1)

Context: 1.1.0 ships `authMode=warn`, so v1 phones still work. Enforcement closes the legacy hole.

Acceptance criteria:
- Decision recorded: the release that flips the default, and the minimum phone APK version.
- Default is `enforce`; a request without or with a wrong `X-FUP-Token` gets `401` and the tray shows a clear "update the phone app" message once, not repeatedly.
- The sticky "v2 seen" flag still prevents a downgrade for devices that authenticated.
- A v1 APK against the new desktop gets the message; a v2 APK is unaffected.
- The user manual and `api-contract.md` are updated; the setting is still reachable for a user who must go back to `warn`.
- `elena` repeats the legacy-compatibility tests (v1 APK, missing token, wrong token, `429`).

Owner: `valeria` (desktop), `lucia` (contract), `elena`.

## B5. Reconnect when `adb reverse` is dropped (P1)

Context: the desktop re-adds `adb reverse tcp:44333 tcp:44333` and `tcp:44334` only on device connect (`Device::connectDevice`). If the adb server restarts or the reverse is removed while the device stays listed, the phone cannot reach the desktop and the WebSocket does not come back.

Acceptance criteria:
- The desktop notices a missing reverse (periodic `adb reverse --list`, or when the WebSocket stays down for a set time) and re-creates both ports without user action.
- Test: `adb reverse --remove-all` while connected; within a bounded time (state the number, for example 30 s) notifications and the WebSocket work again.
- Test: `adb kill-server` and restart; same result.
- No reverse polling storm: bounded frequency, no more than one adb process at a time per device.
- The status widget shows "Paired, reconnecting..." during the gap.

Owner: `valeria`, `elena`.

## B6. "Re-pair" tray action and token rotation (P1)

Context: "Pair again" in the status widget re-sends the current token. "Unpair" now sends the `unpair` broadcast first and the desktop does not re-pair on its own (`unpairedByUser`; done, read from code). Still missing: a tray entry and token rotation. Not implemented.

Acceptance criteria:
- A tray action "Re-pair" per selected device generates a new 256-bit token, stores it, and delivers it with the `pair` broadcast.
- Overlap so that requests with the old token are accepted for a short, documented window while the phone applies the new one (`pendingToken` idea from `decisions_contract_v2.md`), then rejected.
- The old token is invalid afterwards (test with `curl`).
- The token never appears in logs or the process list longer than necessary; the privacy note about `adb` arguments in the decision document is either mitigated or kept as a documented limit.
- Reinstalling the phone app still heals itself without user action.
- Manual and contract updated.

Owner: `valeria`, `lucia`, `sara` review.

## B7. "Clear cache" check and old cache location (P1)

Context: the QA isolation part is done: `FUP_CACHE_DIR` (absolute path without `..`) replaces the cache root (`Defs::localPath`), documented in `build-guide.md` and `project_agents.md` (read from code, not run). `QStandardPaths::CacheLocation` still ignores `HOME` on macOS. What remains: "File > Clear cache" was never checked to delete the icon cache.

Acceptance criteria:
- "Clear cache" removes the icon cache of the selected device (verified) and says what it removed.
- Old data under the previous location is either migrated or documented as safe to delete.

Owner: `valeria`.

## B10. More languages through Qt `.ts` (P2)

Context: English and Spanish ship (121 messages each).

Acceptance criteria:
- Language selection follows the system locale, with a fallback to English and an override in settings.
- A new language is added by creating one `.ts` and listing it in `FUP.pro`; key parity check against `fup_en_US.ts` is documented or scripted.
- Plural forms and the Spanish register rules (neutral, no voseo) are respected; `diego` reviews each language.
- Candidate list decided by the owner (see open decisions).

Owner: `diego`, `valeria`.

## B11. Continuous integration (P1)

Context: `.github/workflows/` does not exist; `docs/project_agents.md` says "not created".

Acceptance criteria:
- A workflow builds the Android debug APK and runs `./gradlew test` on every pull request.
- A macOS job builds the desktop app with Qt 5.15 and fails on warnings the project agrees to treat as errors.
- Windows and Linux jobs are added after B2, or marked as optional until then.
- No secrets in the repository; signing and notarization stay out of CI or use repository secrets and are documented.
- The status badge or result is visible in the README.

Owner: `pablo`.

## B12. Wireless adb pairing (BLE / Wi-Fi) (P2)

Context: FUP needs USB, or adb over network that the user configures by hand.

Acceptance criteria:
- A design note exists first (scope, security, Android versions). Android 11+ wireless debugging pairing (`adb pair`) is the starting point; BLE is evaluated, not assumed.
- The user can pair and connect a phone over Wi-Fi from the FUP window without a terminal.
- The pairing token and the `adb reverse` model still work over a network device; if they cannot, the limit is stated.
- Security review by `sara` before release.

Owner: `valeria`, `sara`.

## B13. Free window dragging in FUP Desktop (workaround) (P2)

Context: phones without a desktop mode of their own (Redmi, MIUI / Android 13) run FUP's shell on the virtual display. Apps open as freeform tasks, but the system draws no title bar or resize handles there, so the user cannot drag a window. Today the shell offers buttons only (long press on a taskbar icon: snap left/right, maximize, center, move in steps, close), implemented with `am task resize` through the `window_action` command. Checked on a Redmi Note 11 Pro (MIUI, Android 13): `am task resize <taskId> l t r b` moves and resizes freeform tasks on the virtual display.

Acceptance criteria:
- A window can be moved by dragging a title bar and resized by dragging its edges and corners, with the pointer in the scrcpy window.
- Design note first, comparing: (a) overlay title bars drawn by the shell (`TYPE_APPLICATION_OVERLAY` on the display; needs the overlay permission and the task bounds), (b) bars drawn by the desktop app over the scrcpy video and turned into `am task resize` calls (no phone-side permission, but latency and bounds polling), (c) keeping the button controls only. The note picks one and states the cost.
- Window bounds are kept inside the free area between the status bar and the taskbar.
- Dragging does not flood adb: updates are throttled and the last position is always applied.
- Only the display owned by this device's FUP Desktop is controlled; the existing validation of package, action and display id stays.
- Works only when the FUP shell is in use (automatic mode on a phone without its own desktop, or the "FUP desktop (workaround)" setting). With the phone's own desktop nothing here is active.
- Tested on the MIUI phone and the emulator, with results in the QA report.

Owner: `valeria` (shell and desktop), `tomas` (interaction design).

## Open decisions for the owner

1. **Leaked keystore.** Rewrite the Git history to remove the tracked `key` file (destructive, needs coordination) or only stop tracking it and rotate? And which key signed the APKs already given to users?
2. **GitHub repository visibility.** Public or private, and when, relative to the history cleanup.
3. **Apple Developer account.** Will there be a Developer ID for notarization, or ship ad-hoc signed with a documented "right-click Open" step?
4. **Release gate.** May 1.1.0 be published as a beta before the real-phone and Windows/Linux checks (B1, B2), or does `main` wait for them?
5. **`authMode` flip.** Which release enforces tokens, and for how long are v1 phones supported?
6. **Listen-only call audio.** Keep it as an experimental, off-by-default option, or remove it if the real phone gives silence?
7. **Windows and Linux support level.** Official platforms from 1.1.x, or "experimental" until B2 is done?
8. **Languages.** Which languages come after English and Spanish?
9. **Distribution channels.** GitHub Releases only, Homebrew cask, F-Droid, Play Store? (Play Store restricts the call permissions FUP uses, so it is probably out; not re-checked against current policy.)
10. **Bundle id and application id.** Keep `org.santech.FUP` and `org.santech.fup` for good? Changing them later breaks updates and settings.
11. **Telemetry and crash reports.** None today; confirm that stays the policy.
