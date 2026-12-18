# Contract v2: decisions

Status: **implemented** in FUP 1.1.0 (desktop and Android). This document keeps
the rationale and the rollout order. The wire format is in
[api-contract.md](api-contract.md) and wins over this document when they differ;
the section "Implementation status and deviations" below lists where the
implementation departs from the original design. Where this document says
"verified" it names what was actually checked in this repository or on this
machine; everything else is design judgement or knowledge of Android/Qt behavior
that still needs a test on real hardware.

## What was checked when the design was written (historical)

- Qt on this machine is 5.15.19 (`qmake -v`). `QtWebSockets.framework` is
  installed. Its headers show `QWebSocketServer::handleConnection(QTcpSocket*)`
  public, `QWebSocket::request()` and `requestUrl()`, and
  `setMaxAllowedIncomingMessageSize`. (Header check only at that time.)
- At that time `app/FUP.pro` had `QT += core gui svg network widgets`. It now has
  `QT += core gui svg network widgets websockets`.
- `FeedBack.kt` sends `deviceId` as a header on every request (Retrofit
  `@Header`). Retrofit 2.11.0 is a dependency. The app module now declares
  `com.squareup.okhttp3:okhttp:4.12.0` explicitly.
- `BroadcastReceiver.kt` dispatches with `when (action)` and now has an `else`
  branch: an unknown action is logged and ignored (debug builds first offer it to
  `DebugTools.handleBroadcast`).
- `app/Device.cpp` already ran `pm grant ... POST_NOTIFICATIONS`.
- `scrcpy --version` is 5.1 and `scrcpy --help` lists `voice-call`,
  `voice-call-uplink`, `voice-call-downlink` audio sources (help text only;
  capture was not tried).

## Decisions in short

1. Token: 256-bit random per device serial, header `X-FUP-Token`, delivered by
   the DUMP-protected `pair` broadcast, 401 + constant-time compare, re-sent
   on every device connect, sticky v2 flag against downgrade.
2. Notification identity is `sbn.key` (desktop key `deviceId/key`); NID is
   display-only. Summaries and empty posts are ignored by the desktop and
   suppressed by Android. `category` is optional.
3. Actions: `actions:[{index,title,hasReply}]` on each notification.
4. Command transport: **WebSocket (B)** on a second port, with the adb
   broadcast kept only as bootstrap/wake channel. No dual command path.
5. HTTP keeps: `/notification`, `/launchers`, `/launcher-icon`,
   `/notifStatus`, new `/hello`.
6. WebSocket carries: all desktop-to-phone commands, their `result`, and
   `call_state` events.
7. Calls: `PHONE_STATE` broadcast plus contacts lookup for events,
   `TelecomManager.acceptRingingCall/endCall` for answer/reject, permissions
   granted with `pm grant`.
8. Audio: listen-only through scrcpy `--audio-source=voice-call*` is a
   candidate, unverified. Two-way voice is not promised.
9. Migration: desktop goes first and is tolerant; `authMode=warn` then
   `enforce`; unknown fields/actions/types are ignored on both sides.
10. Known risk: restricted permissions (`READ_CALL_LOG`,
    `ANSWER_PHONE_CALLS`) and Android 13+ "restricted settings" for sideloaded
    apps; test `pm grant` on real hardware before promising calls.

## Implementation status and deviations

All steps of the table "Ordered implementation steps" were implemented, with
these differences from the design. Facts below were read from the code
(`app/server.cpp`, `app/ws_command_server.cpp`, `app/pairing_auth.cpp`,
`app/Device.cpp`, `app/config.cpp`, and the Kotlin files); this was not
re-run on a phone.

- **authMode**: the default stays `warn` and step 5 (flip to `enforce`) was not
  done. There is no UI to change it: the key is `pairing/authMode` in
  `~/.config/org.santech.FUP`. The sticky `pairing/<serial>/v2` flag is
  implemented.
- **Rotation**: there is no `pendingToken` overlap and no tray "Re-pair". The
  status strip offers "Pair again" (re-sends the same token), "Pair this phone"
  and "Unpair" (sends the `unpair` broadcast first, then deletes the token and
  the sticky flag on the desktop and closes the WebSocket; the in-memory flag
  `unpairedByUser` stops any automatic re-pair until "Pair again" or an adb
  reconnect).
- **Pair delivery**: action names are plain `pair`/`unpair`/`connect`, with
  `--ei contract 2`; v1 actions keep `fup:`. The desktop also re-sends `pair`
  after a `401` or an accepted token-less v2 request, at most once per 30 s.
- **Rate limit**: failures counted per device in 60 s; `429` from the 10th
  failure with `Retry-After: 60`; a valid token always passes. The WebSocket
  `hello` uses the same counter and answers `4401`.
- **Limits**: the 16 MiB body limit was replaced by per-endpoint limits (icons
  1 MB, `/notification` and `/launchers` 512 KB, others 16 KB) and a cap of 16
  simultaneous connections (`503` with `Retry-After`).
- **Browser safety**: any HTTP request with an `Origin` header gets `403`,
  including `OPTIONS` preflights; `Host` must be local.
- **WebSocket**: `hello_ack` is sent only on success (`ok:true`); failures are
  close codes `4400`, `4401`, `4404`, `4409`, `4413`. No legacy window on the
  socket. `wsPort` is omitted from the `/hello` reply when the desktop WebSocket
  server is not listening; Android then falls back to `44334`.
- **Command errors**: the phone sends `bad_request`, `not_found`, `stale`,
  `no_action`, `no_reply_input`, `not_dismissable`, `send_failed`,
  `permission_denied`, `unsupported`. The desktop adds `not_connected`,
  `timeout` and `closed`. `rate_limited` is reserved and not emitted.
- **Calls, Android**: state comes from `TelephonyCallback` (API 31+) or
  `PhoneStateListener`, and the number from the `PHONE_STATE` broadcast, but that
  receiver is registered at runtime (`RECEIVER_NOT_EXPORTED`) by
  `CallMonitor.refresh`, not declared in the manifest as the design assumed. The
  monitor therefore only runs while the app process is alive (the notification
  listener keeps it alive) and **after a permission grant it needs a `connect`
  broadcast** to register. The desktop dialog sends it after the grants.
- **Calls, desktop**: the ring/in-call panel is a custom widget (`CallPopup`), the
  permission prompt is `CallPermissionDialog` (shown once per device), and the
  listen-only button starts scrcpy with
  `--no-video --no-control --no-window --audio-source=voice-call-downlink` behind
  the setting "Listen (experimental)", off by default.
- **Notification UI**: popups are custom widgets (`NotificationCard`,
  `NotificationStack`) with inline actions and reply; the system tray message
  stays as the fallback. See [design_notifications_calls.md](design_notifications_calls.md)
  for the UI deviations.
- **Packaging (step 6)**: `QT += websockets` is linked and `tools/package_macos.sh`
  bundles it for macOS. Linux and Windows packaging was not done.
- **QA gates (steps 4, 10, 13)**: no QA report is stored in this repository; the
  parts that need a real phone remain pending (see the last section).

## 1. Pairing token

### Evaluation of the proposal

The proposal holds up. The adb broadcast is a channel the desktop already
trusts: the receiver requires `android.permission.DUMP`, which only the adb
shell holds, so other phone apps cannot forge `pair`. What the token adds is
authentication of the *HTTP/WebSocket caller*, because any app with `INTERNET`
can connect to `127.0.0.1:44333` on the phone and it reaches the desktop
through `adb reverse`.

Choices:

| Question | Decision | Reason |
|----------|----------|--------|
| Size | 256 bits, base64url (43 chars) | Above the 128-bit floor, fits a header, shell-safe alphabet. |
| Header | `X-FUP-Token` | Custom header forces a CORS preflight (which fails), so a web page cannot POST to localhost with it. |
| Scope | per device serial | A leak affects one device. |
| Compare | SHA-256 of both sides, then constant-time XOR loop | Qt 5.15 has no constant-time compare; hashing removes the length leak. |
| Failure | `401` JSON body, `429` after 10 failures/min | Avoids brute force noise and tray spam. |
| Delivery | `pair` broadcast on every device connect | Idempotent; reinstall heals itself. |
| Rotation | manual "Re-pair", overlap with `pendingToken` | No time-based rotation: nothing crosses a network. |
| Reinstall | token lost, 401 `missing_token`, desktop re-sends `pair` | No user action. |
| Not paired | Android `pairState` UNPAIRED/PENDING/PAIRED/LEGACY, banner in UI, drop (not queue) notifications | Avoids unbounded memory and stale notifications flooding after pairing. |
| Downgrade | sticky `pairing/<serial>/v2` flag | Without it an attacker only has to omit the header. |

### Limits to state honestly

- QSettings is plain text readable by the same desktop user. A same-user
  process that reads the config can read the token. Optional hardening: store
  tokens in the OS keychain (Keychain / Credential Manager / libsecret); this
  needs per-platform code and was not designed here. Check file permissions of
  the config file (0600) when implementing; not verified.
- During pairing the token is in the `adb` process arguments on the desktop,
  visible to other local users through `ps` for a few hundred milliseconds.
  Optional hardening: run `adb shell` and write the `am broadcast` line to its
  stdin. Whether `am` behaves the same through a piped shell was not tested.
- Plain HTTP over the loopback tunnel can be sniffed only by a privileged
  process; accepted.
- Android: exclude the preference file from backup
  (`backup_rules.xml`, `data_extraction_rules.xml`), and never log the token.
- Android 14+ does not matter for `pair`: it is an explicit-component
  broadcast to a manifest receiver with a permission.

## 2. Notification model v2 and command transport

### Key

Why NID failed: `sbn.id` is only unique inside one package (and tag). Two apps,
or two tags of one app, can share `2020`. `sbn.getKey()` encodes
`user|package|id|tag|uid`, so it is unique among active notifications. The
desktop uses `deviceId/key` for show, update, removed, dismiss and action
commands. NID stays only for v1 fallback and display. Residual risk: a key can
be re-used after a notification is removed and re-posted; that is correct
(it is a new post of the same logical notification). For stale commands the
optional `postTime` check answers `stale`.

### Summaries and empties

`FLAG_GROUP_SUMMARY` marks summaries; both sides drop them. A `posted` event
with empty `MSG` and no actions is also dropped. Android suppresses first so
the launch icon upload and the POST are not wasted; the desktop repeats the
rule because v1 Android will keep sending them.

### Transport comparison

| Criterion | (A) adb broadcast + base64 | (B) WebSocket over adb reverse | (C) long polling over HTTP |
|-----------|----------------------------|--------------------------------|----------------------------|
| Viability | Works today (that is how `get_launchers` is sent). | Viable. OkHttp has `WebSocket`; Qt 5.15 has QtWebSockets installed here. | Viable. |
| Reply channel | None. `am broadcast` only returns a result code, so results would need an extra HTTP POST and correlation. | Built in (`result` with `id`). | Result via separate POST. |
| Latency | One `adb` process plus `am` per command. Typically a few hundred ms (estimate, not measured). | Milliseconds on a live socket. | Low, but one connection cycle per command. |
| Reply text with Unicode, quotes | Only safe as base64url of UTF-8 JSON in a single extra, because `adb shell` joins arguments and re-parses them in the phone shell. Size cap needed (the command line is finite). | JSON text frame, no shell, no quoting. | JSON body, no quoting. |
| Reconnect after USB replug | Stateless: nothing to reconnect. | Needs `adb reverse` re-created by desktop and Android reconnect with backoff (OkHttp does not auto-reconnect). | Same as B, but natural since each poll reconnects. |
| Process death on phone | A broadcast starts the process. | Socket lost; desktop must wake the app with `connect` broadcast. | Same as B. |
| Qt side | Already there (`QProcess`). | Add `QT += websockets`, second `QWebSocketServer`, packaging of the module on Linux/Windows. Single-port sharing with the hand-written HTTP parser is not designed (see note). | Custom HTTP server must hold responses open; today it closes after one response and times out in 10 s, so server.cpp changes. |
| Android side | Existing receiver. | OkHttp `WebSocket`, listener, reconnect loop, command dispatcher. No new library (declare okhttp explicitly instead of relying on the transitive one). | OkHttp call with long read timeout, loop. |
| Security surface | Smallest: no listening port, DUMP-protected. | Second loopback port; needs first-message auth and an `Origin` reject (browsers can open WebSockets to localhost). | Same port, same auth as HTTP. |
| Also useful for call events | No (phone-to-desktop). | Yes, same socket, ordered with commands. | Would still need POST for events. |
| Complexity | Lowest | Medium | Medium, and rebuilds WebSocket badly |

Note on one port: the installed headers expose a public
`QWebSocketServer::handleConnection(QTcpSocket*)`, so peeking at the first
bytes of an HTTP connection and handing upgrade requests to it may work. It
was not tried and the existing parser reads the request itself, so the design
uses a second port (`44334`) and a second `adb reverse`. Revisit later.

### Recommendation: B, with A reduced to a bootstrap role

- Move to WebSocket: `notification_action`, `dismiss`, `call_answer`,
  `call_reject`, `call_hangup`, their `result`, and `call_state` events.
- Stay on HTTP: notifications (posted/removed), launcher list, launcher
  icons, `notifStatus`, `/hello`.
- Stay on broadcast: `pair`, `unpair`, `connect`, and the v1 actions.
- No command queueing and no automatic fallback to the broadcast for commands
  in v2.0. If the socket is down the UI disables actions and wakes the app.
  A fallback path doubles the surface and quoting rules for little gain. (If
  call answer proves too fragile when the process is dead, a fallback for
  `call_answer`/`call_reject` only can be added later with base64url payloads.)

Why not keep moving notifications to the WebSocket: they work today, are
authenticated by the same token, and keeping them on HTTP lets a v2 Android
still work against a v2 desktop whose WebSocket is blocked.

### Executing actions on Android (judgement, not yet tested)

- `PendingIntent.send(context, 0, intent)`; with reply, build the intent with
  `RemoteInput.addResultsToIntent(remoteInputs, intent, bundle)`.
- Android 10+ background activity start limits may block actions that open an
  activity. A `NotificationListenerService` is a bound system-privileged
  component, but this was not verified; QA must try an action that opens an
  activity and one that only sends a broadcast.
- `cancelNotification(key)` fails silently for ongoing/non-clearable
  notifications; report `not_dismissable` by checking `isClearable` first.
- Desktop: `QSystemTrayIcon::showMessage` cannot show buttons or a reply box.
  Notification actions need a custom popup widget or native notification APIs
  per platform; this is desktop UI work not covered by this contract.

## 3. Phone calls

### Android APIs

| Need | API | Permission | Notes |
|------|-----|------------|-------|
| State changes | Manifest `BroadcastReceiver` for `android.intent.action.PHONE_STATE` (implicit broadcast exempt from the background limit) | `READ_PHONE_STATE` | Starts a cold process. Known to deliver more than one broadcast per transition; dedupe in a small state machine. |
| Number | `EXTRA_INCOMING_NUMBER` from that broadcast | `READ_CALL_LOG` on API 28+ | May be empty. Outgoing calls give no number here. |
| Display name | `ContactsContract.PhoneLookup` | `READ_CONTACTS` | Optional; empty string when denied. `READ_CALL_LOG` cached names are not available at ring time. |
| Answer | `TelecomManager.acceptRingingCall()` | `ANSWER_PHONE_CALLS` | API 26+. On API 24-25 answer `unsupported`. |
| Reject / hang up | `TelecomManager.endCall()` | `ANSWER_PHONE_CALLS` | API 28+. Check deprecation status on API 34+ when implementing. |

Alternatives rejected: `CallScreeningService` and `InCallService` need the
call-screening or default-dialer role, which is a user-facing role change and
far larger than this feature needs. `TelephonyCallback` (API 31+) gives state
but no number.

Runtime permissions can be granted from the desktop with `pm grant`, exactly
as FUP already does for `POST_NOTIFICATIONS`. Risks to test before promising
the feature:

- `READ_CALL_LOG` is a hard-restricted permission on Android 10+ for apps not
  exempted by the installer. Whether `pm grant` works for an adb-installed
  APK on current Android versions is not verified.
- Android 13+ may require the user to allow "restricted settings" for
  sideloaded apps (already relevant for notification access).
- Google Play restricts `READ_CALL_LOG` and `ANSWER_PHONE_CALLS` to default
  phone/assistant handlers. FUP is distributed as an APK, so this only blocks
  a Play Store release. Not re-verified against current policy text.

### Audio: what is feasible

| Capability | Status |
|------------|--------|
| Ring notice with number and name on desktop | Feasible; pending test on emulator and phone. |
| Answer and reject from desktop | Feasible with `ANSWER_PHONE_CALLS`; pending test. |
| Listen to the call on the desktop (one way, phone to desktop) | Candidate: `scrcpy --no-video --no-control --audio-source=voice-call-downlink` (or `voice-call`). The options exist in scrcpy 5.1's help here. Whether the capture returns audio depends on the phone and Android version (call capture is often blocked or returns silence); not tested. |
| Desktop microphone to the phone call | **Not feasible with scrcpy** (no desktop-to-phone audio path) and Android does not let an app inject audio into a cellular call. |
| Two-way voice | Would need Bluetooth HFP between phone and desktop (the desktop acting as a headset). Not designed, not verified, and macOS HFP support for third-party apps is limited. Do not promise it. |

### Testing on the emulator

```
adb emu gsm call 5551234567      # incoming call: ringing
adb emu gsm accept 5551234567    # answer: offhook
adb emu gsm cancel 5551234567    # hang up: idle
```

The emulator cannot prove real call audio capture or `pm grant` behavior on a
hard-restricted permission on a physical device; those need a real phone.

## Ordered implementation steps

All steps below are done (step 5 was not flipped, see above). Rule: the **desktop changes first** at each stage, tolerant of v1 Android;
Android changes second. After every step both v1 and v2 peers still work
(see the compatibility matrix in the contract).

Ownership (from CLAUDE.md): desktop `app/` and Android
`server/app/src/main/java/org/santech/fup/` are client code (`valeria`);
Gradle, packaging and signing are `pablo`; contract and review are `lucia`;
QA is `elena`; user docs `carmen`.

| # | Step | Files | Owner | Why it is safe |
|---|------|-------|-------|----------------|
| 0 | Confirm unknown broadcast actions are ignored on Android; confirm OPTIONS sends no CORS headers on desktop. | `BroadcastReceiver.kt`, `app/server.cpp` | valeria | Pure check. |
| 1 | Desktop tolerant parse: accept and ignore unknown fields; add `key` identity with legacy fallback; ignore group summaries and empty posts; update-in-place on repeated `key`; add `X-FUP-Contract: 2` response header. | `app/server.{h,cpp}`, `app/Device.{h,cpp}`, `app/notificationhelper.{h,cpp}` | valeria (desktop) | v1 Android sends no new fields and ignores the new response header. |
| 2 | Desktop pairing, `authMode=warn`: token generation (`QRandomGenerator::system`), config storage, constant-time compare, `pair` broadcast on device connect, `POST /hello`, 401/429 bodies, sticky v2 flag. Log missing tokens, accept them. | `app/config.{h,cpp}`, `app/Defs.{h,cpp}`, `app/Device.{h,cpp}`, `app/devicesmanager.{h,cpp}`, `app/server.{h,cpp}` | valeria (desktop) | v1 Android ignores `pair` and keeps working in the legacy window. |
| 3 | Android pairing and model v2: handle `pair`/`unpair`/`connect`; store token privately and exclude from backup; OkHttp interceptor adding `X-FUP-Token`, `X-FUP-Contract`; `POST /hello`; `pairState`; payload v2 fields (`key`, `id`, `tag`, `postTime`, `isGroupSummary`, `groupKey`, `ongoing`, `actions`); suppress summaries/empties; optional `category`. | `Defs.kt`, `BroadcastReceiver.kt`, `FeedBack.kt`, `MsgHelper.kt`, `NotificationService.kt`, `MainActivity.kt` (banner), `res/xml/backup_rules.xml`, `res/xml/data_extraction_rules.xml` | valeria (Android) | v1 desktop ignores new fields and headers; legacy mode when no `X-FUP-Contract` comes back. |
| 4 | QA gate: emulator and a real phone. Two notifications with the same id and different pkg/tag; summary and empty post; reinstall; wrong and missing token (curl); v1 APK against v2 desktop and the reverse. | none (test only) | elena | Verifies steps 1-3 before enforcing. |
| 5 | Flip default to `authMode=enforce` in the release that ships the v2 APK; keep the sticky flag. | `app/config.cpp`, tray UI warning | valeria (desktop) | Old APKs get a clear 401; tray shows "update the phone app". |
| 6 | Dependencies and packaging: `QT += websockets` in `FUP.pro`; ship QtWebSockets in macOS/Linux/Windows bundles; explicit `com.squareup.okhttp3:okhttp` line in the app module. | `app/FUP.pro`, `server/app/build.gradle.kts`, packaging scripts | pablo | Build-only change. |
| 7 | Desktop WebSocket server: second port (default `44334`), `adb reverse` of both ports, `hello` auth within 5 s, reject `Origin`, one connection per device, ping/pong, `result` routing with 5 s timeout, `sendCommand` API, close codes. | `app/server.{h,cpp}` (or new `app/wsserver.{h,cpp}`), `app/Device.{h,cpp}`, `app/devicesmanager.cpp`, `app/FUP.pro` | valeria (desktop) | Nothing connects until Android knows `wsPort`, so v1 Android is unaffected. |
| 8 | Android WebSocket client: connect when `/hello` returns `wsPort`; backoff reconnect; command dispatcher for `notification_action` and `dismiss`; `result`; stay in legacy mode on a `/hello` 404. | new `CommandSocket.kt`, `NotificationService.kt`, `FeedBack.kt`, `BroadcastReceiver.kt` | valeria (Android) | v1 desktop answers `/hello` 404, so no WebSocket is attempted. |
| 9 | Desktop UI for actions: popup with action buttons and reply box, disabled when the socket is down; dismiss from desktop. | `app/notificationhelper.{h,cpp}`, `app/mainwindow.{h,cpp}` | valeria (desktop), design input from `tomas` | Hidden when the notification has no actions. |
| 10 | QA gate: actions, reply with Unicode and quotes, dismiss, USB replug, adb server restart, app force-stop, Android 14+ activity-launching action. | none | elena | Confirms the transport decision. |
| 11 | Calls, Android: manifest permissions, `PHONE_STATE` receiver and state machine, contact lookup, `call_state` over WebSocket (snapshot after `hello_ack`), `call_answer`/`call_reject`/`call_hangup`, `capabilities.calls` in `/hello`. | `AndroidManifest.xml`, new `CallMonitor.kt`, `CommandSocket.kt`, `FeedBack.kt` | valeria (Android); manifest review by `pablo` | v1 desktop never opens the socket; v2 desktop ignores unknown event types until step 12. |
| 12 | Calls, desktop: `pm grant` for the four permissions next to `POST_NOTIFICATIONS`, ring popup with Answer/Reject, `call_*` commands, optional "Listen" button starting scrcpy with `--no-video --no-control --audio-source=voice-call-downlink` (behind a setting, off by default, labeled experimental). | `app/Device.{h,cpp}`, `app/notificationhelper.{h,cpp}`, `app/mainwindow.{h,cpp}`, `app/config.{h,cpp}` | valeria (desktop) | Feature is hidden when `capabilities.calls` is empty. |
| 13 | QA gate for calls: `adb emu gsm call/accept/cancel`; denied permissions; hidden number; a real phone for `pm grant` of restricted permissions and for scrcpy call audio. | none | elena | Decides whether listen-only audio ships. |
| 14 | Docs: user manual (pairing message, call permissions, what audio is and is not supported), update `project_agents.md` lucia section (it still describes an older schema) and `architecture.md`. | `docs/*` | carmen, lucia | Documentation only. |

Steps 7-9 (actions) and 11-12 (calls) can proceed in parallel after step 6 on
different files, but share `Device.{h,cpp}`, `FeedBack.kt` and `CommandSocket`
so merge them one after another in the order above.

## Not verified

This documentation pass read the code; it did not run anything. As far as it
can tell, these points still need a real phone or a test that is not recorded in
the repository:

- OkHttp WebSocket and QtWebSockets behavior under USB replug, adb server
  restart and app force-stop (design knowledge, not a recorded test).
- `adb shell` stdin variant for pairing, keychain options (never designed).
- `pm grant` for `READ_CALL_LOG` and `ANSWER_PHONE_CALLS` on a sideloaded APK,
  Android 13+ restricted-settings effect on calls, `endCall()` deprecation on
  API 34+.
- Whether `PendingIntent.send` from the listener service can start activities in
  the background on current Android.
- scrcpy call capture on real hardware; two-way audio (not designed, not
  promised).
- Latency numbers for the broadcast path are an estimate.
- Behavior with call waiting / multiple simultaneous calls (the `callId` state
  machine assumes one active session).
- Xiaomi (MIUI / HyperOS): the whole flow is untested on a real phone until
  "Instalar vía USB" is enabled by the user.
