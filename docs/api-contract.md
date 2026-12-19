# FUP API Contract

Status: **v1 and v2 are implemented** (FUP 1.1.0, desktop and Android).
Rationale, alternatives and the rollout order live in
[decisions_contract_v2.md](decisions_contract_v2.md). Sections marked `[v1]`
describe behavior that is older and stays valid. Sections marked `[v2]` are
the v2 additions; the text was aligned with the desktop (`app/server.cpp`,
`app/ws_command_server.cpp`, `app/pairing_auth.cpp`, `app/Device.cpp`,
`app/Defs.cpp`) and the Android code (`Pairing.kt`, `Handshake.kt`,
`CommandSocket.kt`, `CommandDispatcher.kt`, `CallMonitor.kt`,
`BroadcastReceiver.kt`, `MsgHelper.kt`, `FeedBack.kt`, `desktop/DesktopLauncher.kt`). What was only
read, not run, is listed at the end of the decisions document.

## Overview

The desktop application is the HTTP server and the Android companion is the
client. The server listens on localhost only, on port `44333` by default. Android
reaches it through ADB reverse port forwarding; the server is not exposed on the
local network.

v2 adds, without removing anything from v1:

1. A per-device pairing token (authentication) on every Android-to-desktop
   request.
2. Notification model v2 (stable key, group summary flag, actions).
3. A persistent WebSocket channel (port `44334`, also through `adb reverse`)
   for desktop-to-phone commands and for call events.
4. Phone call events and commands.
5. Additive items of 1.1.0 that did not change the contract number: the
   `POST /wallpaper` endpoint, and the WebSocket request `launch_on_display`
   (phone to desktop). The desktop reads the identity of a phone (name, brand,
   model) over `adb`, not over this contract; see "Device identity".

## Versioning and compatibility [v2]

- The contract version is an integer. v1 is implicit (no marker). v2 is
  announced with the header `X-FUP-Contract: 2`.
- Android sends `X-FUP-Contract: 2` on every HTTP request. The desktop sends it
  on every HTTP response (including `503`). A response without the header means
  "v1 peer".
- All new JSON fields are additive. **Receivers must ignore unknown fields and
  unknown message types**, never fail on them. Senders must tolerate missing
  optional fields.
- Unknown broadcast `action` values on Android are ignored (logged, no crash).
  Unknown WebSocket `type` values are answered with
  `result {ok:false, error:"unsupported"}` when they carry an `id`, otherwise
  ignored. The desktop does the same for unknown phone-to-desktop types.

Compatibility matrix:

| Desktop | Android | Behavior |
|---------|---------|----------|
| v1 | v1 | Today's v1 behavior. |
| v2 | v1 | Works. No token header arrives, so the desktop accepts the request only while the legacy window is open for that device (see Authentication). No actions, no calls. The `pair` broadcast is ignored by v1 Android. With `authMode=enforce` a v1 phone gets `401`. |
| v1 | v2 | Works. The v1 desktop answers `POST /hello` with `404` and without `X-FUP-Contract`, so v2 Android falls into legacy mode (`LEGACY`): no WebSocket, no actions, no "not paired" error. |
| v2 | v2 | Full feature set. |

## Authentication / pairing [v2]

### Threat model

Goal: reject notification and launcher injection from (a) other apps on the
phone that can open `localhost:44333` through the reverse tunnel, (b) other
local processes or a browser page on the desktop that can reach
`127.0.0.1:44333` and guess an adb serial.

Not covered (stated honestly): a process running as the same desktop user that
can read the FUP config file or the process list during pairing. Hardening for
that (OS keychain, sending the broadcast over stdin) is optional and described
in the decisions document.

### Token

- 256 bits from `QRandomGenerator::system()`, encoded as base64url without
  padding: 43 characters of `[A-Za-z0-9_-]`.
- One token per device serial, generated on first use and stored on the desktop
  in the config file `~/.config/org.santech.FUP` (INI, created with owner-only
  permissions) under `pairing/<serial>/token`. On Android it is stored in the
  private SharedPreferences file `fup_pairing` (`pairToken`), which the backup
  and data-extraction rules exclude. Android accepts a token that matches
  `[A-Za-z0-9._-]{16,128}`.
- Header name on HTTP requests: **`X-FUP-Token`**. On the WebSocket the token
  travels in the first message (`hello`), never in the URL or the upgrade
  headers.

### Delivery (desktop to phone, trusted channel)

```
adb -s <serial> shell am broadcast -a android.intent.action.VIEW \
  -n org.santech.fup/org.santech.fup.BroadcastReceiver \
  --es action pair --es deviceId <serial> --es token <token> --ei contract 2
```

- The action names are plain `pair`, `unpair` and `connect`. The v1 actions keep
  their `fup:` prefix (`fup:get_launchers`, ...).
- The `contract` extra is sent as an int (`--ei`); the Android receiver does not
  read it today.
- The receiver is protected by `android.permission.DUMP` (held by the adb shell
  only), so apps cannot forge `pair`.
- The desktop sends `pair` every time a device (re)connects (`connectDevice`),
  not only the first time. This makes reinstall and cleared app data
  self-healing. It also sends it when it answers a request with `401` or accepts
  a v2 request without a valid token (at most once per 30 seconds per device),
  and when the user chooses "Pair again" / "Pair this phone" (no throttle).
- Android handles `unpair` by clearing the token, closing the WebSocket and
  cancelling pending hello retries. The desktop UI action "Unpair" sends this
  (DUMP-protected) broadcast first, then deletes the desktop-side token and
  sticky flag, closes the WebSocket and sets the in-memory flag
  `unpairedByUser`, so the desktop does not re-pair on its own (neither on the
  next request from the phone nor on the periodic `pair`). The flag is cleared
  by "Pair again" / "Pair this phone" or by an adb reconnect (`connectDevice`).
- The token is never logged on either side.

### Verification on the desktop

Order of checks for every Android-to-desktop POST:

1. Request-level checks (headers, `Host`, `Origin`, sizes): see Protocol Limits.
2. `deviceId` header missing: `400`. Device unknown: `404`.
3. Token check: `401` or `429`.
4. Body parsing and the rest (`400`, ...).

Token check:

- Compare `SHA-256(presented)` with `SHA-256(stored)` using a constant-time
  loop (no early exit; hashing first removes the length leak). A presented
  value longer than 256 characters is a failure.
- Missing or malformed header counts as a failure, same response as a wrong
  token (apart from the `reason` field).
- **A valid token is always accepted**, even while failures are counted, so
  noise from another app cannot lock the real phone out.
- Failures are counted per device in a 60 second window. Failures 1 to 9 answer
  `401`; from the **10th** failure in the window the answer is `429 Too Many
  Requests` with `Retry-After: 60` and body `{"error":"too_many_requests"}`,
  and one tray warning is shown per blocked period (not one per request). A
  `429` does not re-send `pair`.
- On a `401` for a known device the desktop re-sends the `pair` broadcast, at
  most once per 30 seconds per device.

Error body (JSON, `Content-Type: application/json`):

```json
{"error": "unauthorized", "reason": "missing_token"}
```

`reason` is `missing_token` or `bad_token`. Other errors keep their plain text
bodies.

### Legacy window (migration)

Config key `pairing/authMode` in the desktop config file (there is no UI for it
yet; edit the file):

| Value | Behavior |
|-------|----------|
| `warn` | **Default.** Requests without a valid token are accepted while the device has not authenticated before; one warning per minute is logged. |
| `enforce` | Requests without a valid token get `401`. |

Even in `warn` mode, once a device has completed one authenticated request (any
HTTP request with a valid token, including `/hello`, or a successful WebSocket
`hello`) the desktop sets the **sticky** flag `pairing/<serial>/v2 = true` and
treats that device as `enforce`. This stops a downgrade by simply omitting the
header. The flag survives restarts; "Unpair" removes it.

### Pairing state and the phone

- Desktop UI state per device (`Device::pairingState`): `Paired` when the sticky
  flag is set; otherwise `Legacy` when a request without `X-FUP-Contract` and
  without token arrived after the `pair` broadcast (accepted in the legacy
  window); otherwise `Pending` when a `pair` broadcast was sent (a request with
  `X-FUP-Contract` >= 2 but without a valid token stays `Pending` and makes the
  desktop send `pair` again); otherwise `Unpaired`.
  The WebSocket state is shown separately ("Paired, reconnecting...").
- Android reports the state as `pairState`:
  - `UNPAIRED`: no token stored.
  - `PENDING`: token stored but not yet accepted (the last `/hello` or request
    got `401`, or `/hello` answered `2xx` with `paired:false`).
  - `PAIRED`: a response with `X-FUP-Contract >= 2` and a 2xx status.
  - `LEGACY`: `/hello` was answered without `X-FUP-Contract` (v1 desktop).
  Only `/hello` can decide `LEGACY`, so one stray error on another route cannot
  drop a working session.
- While `UNPAIRED` or `PENDING` Android drops outgoing notifications and
  launcher/icon uploads (no unbounded queue), retries `/hello` with backoff 5,
  10, 20, 40, then every 60 seconds (60 repeating), and shows "Not paired: connect the phone to
  FUP on the desktop" in its UI. Launchers and icons are re-sent after the
  transition to `PAIRED` or `LEGACY`. A `/hello` answered with `paired:false`
  never opens the WebSocket: the state is `PENDING` (token stored) or
  `UNPAIRED`. Hellos that are not forced (app resume, service start) are at
  least 5 seconds apart; pair/connect and backoff retries are not limited.

### CSRF / browser notes

- Any HTTP request that carries an `Origin` header gets `403` with plain text
  `Cross-origin requests are not allowed`, **including `OPTIONS`**. Browsers send
  `Origin`; the phone's OkHttp client does not. `OPTIONS` without an `Origin`
  answers `204` and never carries `Access-Control-Allow-*` headers.
- The `Host` header must be a local one (`127.0.0.1`, `localhost` or `[::1]`, optionally
  with the port); otherwise `400`.
- The WebSocket server rejects any upgrade that carries an `Origin` header
  (WebSockets are not protected by CORS): the connection is refused or closed
  with `4400`.

## Android-to-Desktop Endpoints

All POST requests require the `deviceId` header. The value must be an Android
device serial currently known to the desktop application. JSON requests use
UTF-8 and a normal HTTP `Content-Length` header. In v2 they also carry
`X-FUP-Token` and `X-FUP-Contract: 2` (see above).

### POST /hello [v2]

Handshake and capability report. Sent after pairing, on app start, when the
notification listener connects, on a `connect` broadcast, and when a capability
changes (for example a runtime permission is granted and `connect` arrives).

**Request body** (max 16 KiB):

```json
{
  "contract": 2,
  "appVersion": "1.1.0",
  "sdk": 34,
  "capabilities": {
    "notificationAccess": true,
    "actions": true,
    "calls": {"state": true, "number": true, "contacts": false, "answer": true},
    "websocket": true
  }
}
```

`calls.state`, `number`, `contacts` and `answer` mean READ_PHONE_STATE,
READ_CALL_LOG, READ_CONTACTS and ANSWER_PHONE_CALLS (the last one also needs
Android 8 or later) are granted.

**Response**: `200 OK`, JSON:

```json
{"contract": 2, "paired": true, "wsPort": 44334}
```

`paired` is true when the request carried a valid token. `wsPort` tells Android
which port to use for the WebSocket; the desktop leaves the field out when its
WebSocket server is not listening, and Android then falls back to the default
`44334`. A v1 desktop answers `404` without `X-FUP-Contract`, which puts Android
in legacy mode.

**Errors**: `400`, `401`, `404`, `429`.

### POST /notification [v1 + v2]

Push notification data from Android to the desktop.

**Request body** (max 512 KB): JSON array.

v1 element (still valid, still produced by v1 Android):

```json
[
  {
    "status": "posted",
    "NID": "42",
    "MSG": "Notification body text",
    "PKGID": "com.example.app",
    "PKGNAME": "Example App",
    "category": "message",
    "chanel": "default",
    "icon": "icon.png",
    "end": "end"
  }
]
```

v2 element (additive fields in the second block):

```json
[
  {
    "status": "posted",
    "NID": "2020",
    "MSG": "Alice: are you there?",
    "PKGID": "com.example.chat",
    "PKGNAME": "Chat",
    "category": "",
    "chanel": "messages",
    "icon": "icon.png",
    "end": "end",

    "key": "0|com.example.chat|2020|thread-7|10234",
    "id": 2020,
    "tag": "thread-7",
    "postTime": 1760000000000,
    "isGroupSummary": false,
    "groupKey": "chat_group",
    "ongoing": false,
    "actions": [
      {"index": 0, "title": "Reply", "hasReply": true},
      {"index": 1, "title": "Mark as read", "hasReply": false}
    ]
  }
]
```

Field rules (v2):

- `otpContext` (optional string, at most 8 KiB): title, ticker, text, big text and text lines of the
  notification joined by newlines. The desktop uses it only locally to detect one-time codes; it is never
  displayed, logged or stored.

| Field | Type | Rule |
|-------|------|------|
| `key` | string | `StatusBarNotification.getKey()`. **The only identity field.** Unique per user/package/id/tag. Opaque to the desktop (it contains `|`, never parse it). The desktop shows an interactive popup only when it is present. |
| `NID` | string | Kept for v1 compatibility and display only. It is **not unique** (two different notifications reached the desktop with NID `2020`). |
| `id`, `tag` | int, string | `sbn.id` and `sbn.tag` (`""` when null). Informational. |
| `postTime` | int64 | `sbn.postTime`, epoch ms. Used to detect staleness in commands. |
| `isGroupSummary` | bool | Android never sends summaries (it drops them before uploading), so it is always `false` from v2 Android; the desktop still ignores any with `true`. |
| `groupKey` | string | `sbn.groupKey`, may be empty. |
| `ongoing` | bool | `FLAG_ONGOING_EVENT`. The desktop never pops up ongoing notifications. |
| `category` | string | **Optional**. Absent or `""` when the app did not set one. The desktop must not require it and must not use it as a key (v1 icon names embed it, which is only an icon cache name). |
| `actions` | array | Optional, empty or absent when none. See below. |

Desktop rules (v2):

- Identity on the desktop is `deviceId + "/" + key`. If `key` is missing (v1
  Android) fall back to `deviceId + "/legacy:" + PKGID + ":" + NID`, accepting
  that collisions are possible there. Without a `key` the desktop uses the plain
  tray message, never a popup.
- A `posted` with a key already shown is an **update**: replace the toast, do
  not stack. Re-show only when `MSG` changed.
- `removed` carries at least `status`, `key` (v2) or `PKGID`+`NID` (v1). The
  desktop closes the popup with the same identity.
- **Ignore** (answer `200`, do not show) when `isGroupSummary` is true, or when
  `status` is `posted` and `MSG` is empty and `actions` is empty. Android also
  suppresses both cases before sending; the desktop check is the safety net.
- Order guarantee kept from v1: the notification icon is uploaded before the
  notification that references it.

`actions` element:

| Field | Type | Rule |
|-------|------|------|
| `index` | int | Position in `Notification.actions`. Entries with a null `actionIntent` are skipped but keep their original index, so `index` is stable. |
| `title` | string | Action label, truncated to 64 characters. |
| `hasReply` | bool | True when the action has a `RemoteInput` with `allowFreeFormInput`. |

At most 5 actions are sent.

**Response**: `200 OK` with body `received`.

**Errors**:
- `400 Bad Request` — Malformed JSON body.
- `401 Unauthorized` — v2: missing or wrong token.
- `404 Not Found` — Unknown device.
- `413 Payload Too Large` — Body over 512 KB.
- `429 Too Many Requests` — v2: too many authentication failures.

### POST /launchers [v1]

Push the launcher list and notification permission status.

**Headers**:
- `notifStatus` — `true` or `false`.

**Request body** (max 512 KB): JSON array.

```json
[
  {
    "LAUNCHER_PKG": "com.example.app",
    "LAUNCHER_ACTY": "com.example.app.MainActivity",
    "LAUNCHER_LABEL": "Example App"
  }
]
```

**Response**: `200 OK` with body `received`.

**Errors**:
- `400 Bad Request` — Malformed JSON body.
- `401 Unauthorized` — v2.
- `404 Not Found` — Unknown device.
- `413 Payload Too Large` — Body over 512 KB.

### POST /launcher-icon [v1]

Upload a launcher icon. The desktop returns `204 No Content` when an icon with
the same bytes is already cached, otherwise it stores the uploaded icon.

**Headers**:
- `pkgId` — Package name, for example `com.example.app` (must be a safe file name).
- `originalSize` — Decoded icon size in bytes (1 to 1 048 576).

**Request body** (max 1 MB): Base64-encoded PNG bytes.

**Responses**:
- `200 OK` with body `received` — Icon uploaded.
- `204 No Content` — Matching icon already cached.

**Errors**:
- `400 Bad Request` — Invalid icon headers or malformed base64 body.
- `401 Unauthorized` — v2.
- `404 Not Found` — Unknown device.
- `413 Payload Too Large` — Body over 1 MB.

Icons and the launcher list **stay on HTTP** in v2.

### POST /wallpaper [v2, additive]

Upload the phone's wallpaper, which the desktop shows inside the device icon
(device cards and the Home window). Android sends it after every
`/hello` that ends in `PAIRED` or `LEGACY`, so the desktop learns it on each
connect. A v1 desktop answers `404` (unknown route) and Android ignores the
failure.

**Headers**:
- `deviceId` — required, as for every POST.
- `originalSize` — the Android client sends the decoded JPEG size in bytes, but
  the desktop does **not** read or validate it (unlike `/launcher-icon`).
- `Content-Type` — Android sends `image/jpeg`. The desktop ignores it: the body
  is always Base64 text.

**Request body** (max 1 MB, checked against `Content-Length`): Base64 of the
image bytes, standard alphabet, strict (length a multiple of 4, `=` padding only
at the end, no line breaks; the Android client uses `NO_WRAP`). The decoded
bytes must also be 1 MiB or less, so with the 1 MB body limit the image is at
most about 768 KB. The desktop accepts any image format Qt can decode; Android
sends a JPEG scaled to 800 px on its long side at quality 80.

**Responses**:
- `200 OK` with body `received` — stored (new image or different bytes).
- `204 No Content` — the stored wallpaper has the same bytes; nothing changes.

**Errors**:
- `400 Bad Request` — `Malformed wallpaper body` (empty, not valid Base64 or
  decoded size over 1 MiB) or `Invalid wallpaper image` (Qt cannot decode it as
  an image, or the file could not be written).
- `401 Unauthorized` — v2: missing or wrong token.
- `404 Not Found` — Unknown device.
- `413 Payload Too Large` — Body over 1 MB.
- `429 Too Many Requests` — v2: too many authentication failures.

Storage and effects on the desktop: the bytes are written atomically to
`<cache>/org.santech.fup/<deviceId>/wallpaper.jpg` (whatever the image format;
see `Defs::localWallpaperPath`; the folder is owner-only), and the desktop
redraws the device card and the Home window of that device. Forgetting the
device deletes the file.

Android behavior (`MsgHelper.syncWallpaper`): runs after every accepted
`/hello`, scales the wallpaper and uploads it only when its hash differs from
the last upload accepted in this process (the hash is kept in memory, so a new
process uploads again, and the desktop then answers `204`); a `200` or `204`
counts as sent. It needs `READ_EXTERNAL_STORAGE` / `READ_MEDIA_IMAGES`, which the desktop
grants with `pm grant` on connect. The Android client drops images over
1 048 576 **raw** bytes, but the HTTP body is Base64 (4/3 larger), so a JPEG
between about 768 KB and 1 MB reaches the desktop as a body over 1 MB and gets
`413`. At 800 px and quality 80 this is not expected in practice; a failed
upload is tried again after the next `/hello`.

### POST /notifStatus [v1]

Report Android notification permission status to the desktop.

**Request body** (max 16 KiB): JSON object.

```json
{
  "notifStatus": "true"
}
```

**Response**: `200 OK` with body `received`.

**Errors**:
- `400 Bad Request` — Malformed JSON body.
- `401 Unauthorized` — v2.
- `404 Not Found` — Unknown device.

## Desktop-to-Phone: commands and call events over WebSocket [v2]

### Why a WebSocket

Commands need a reply (success, stale, failed), low latency and a path that
survives USB replug without spawning `adb shell` for every action. Details
and the comparison with broadcast and long polling are in
[decisions_contract_v2.md](decisions_contract_v2.md).

### Connection

- Desktop: `QWebSocketServer` on `127.0.0.1:<wsPort>`, default `44334`
  (`Defs::wsPort`). Bound to loopback only. If the port is busy the desktop
  keeps running without the command channel.
- The desktop runs `adb -s <serial> reverse tcp:44334 tcp:44334` next to the
  existing `tcp:44333` reverse, every time the device connects.
- Android: OkHttp `WebSocket` to `ws://127.0.0.1:44334/v2/ws`, started after a
  `/hello` that ended in `PAIRED` (port from `wsPort`). It is also re-opened
  after a `connect` broadcast (which runs `/hello` again) and when the
  NotificationListenerService connects. Reconnect with backoff 1 s, 2 s, 5 s,
  10 s, 30 s (max), reset on success. OkHttp does not reconnect by itself.
- Any other path, a non-local `Host`, or an `Origin` header: the desktop closes
  with `4400`.
- Keep-alive: protocol pings every 20 s from both sides (OkHttp
  `pingInterval(20s)`, `QWebSocket::ping`). The desktop closes with `1001` after
  two missed pongs.
- The desktop closes with `4400` any socket whose first message is not a valid
  `hello` within 5 seconds. It allows at most 32 simultaneous sockets.
- One live connection per device. A new authenticated connection for the same
  `deviceId` closes the old one with code `4409`.
- Text frames only, UTF-8 JSON objects, max 64 KiB per message. Binary frames
  are closed with `4400`; a text message over 64 KiB with `4413`; text that is
  not a JSON object with `4400`.
- Unlike HTTP there is **no legacy window**: the WebSocket always requires a
  valid token, whatever `authMode` is.

Close codes (application range):

| Code | Meaning |
|------|---------|
| `4400` | Bad request: rejected upgrade, `hello` timeout, first message not `hello`, bad JSON, binary frame, too many sockets. |
| `4401` | Unauthorized: wrong or missing token (also when the device is rate limited). |
| `4404` | Unknown device. |
| `4409` | Replaced by a newer connection of the same device. |
| `4413` | Message too large. |

On `4401` or `4404` Android stops reconnecting and schedules exactly one
`POST /hello` through the hello backoff, which reopens the socket once the desktop accepts the phone.

### Envelope

Every message is a JSON object:

```json
{"v": 2, "type": "<name>", "id": "<optional, set on requests>", "...": "..."}
```

`id` is a string chosen by the sender of a request (the desktop uses `d-<n>`)
and is echoed in the `result` message. Events have no `id`.

### hello (phone to desktop, must be the first message)

```json
{"v": 2, "type": "hello", "deviceId": "emulator-5554", "token": "<token>", "contract": 2}
```

Reply from the desktop on success:
`{"v":2,"type":"hello_ack","ok":true}`. `ok` is always `true`: a failure is
**never** a `hello_ack` with `ok:false`, it is a close frame (`4401`, `4404` or
`4400`). After `hello_ack`, a phone with an active call sends the current
`call_state` snapshot at once. A second `hello` on an open socket is ignored.

### Commands (desktop to phone)

| `type` | Fields | Behavior |
|--------|--------|----------|
| `notification_action` | `key`, `index`, optional `reply`, optional `postTime` | Fire the `PendingIntent` of `Notification.actions[index]`. With `reply`, put the text into the first free-form `RemoteInput` of that action via `RemoteInput.addResultsToIntent` first. If `postTime` is present and differs from the active notification's, answer `stale`. |
| `notification_open` | `key`, optional `displayId` (integer, default 0) | Fire `Notification.contentIntent` (what a tap on the notification opens: the chat, the order, the link). With `displayId` > 0 the intent is launched on that display (`ActivityOptions.setLaunchDisplayId`, Android 8+) so it opens inside the scrcpy window of that app; since Android 14 the background start is allowed explicitly. A notification that cancels itself when tapped (`FLAG_AUTO_CANCEL`, not ongoing) is cancelled after a successful send. Errors: `not_found`, `no_content_intent`, `unsupported`, `send_failed`. |
| `dismiss` | `key` | `NotificationListenerService.cancelNotification(key)`. `not_dismissable` for ongoing or non-clearable notifications. |
| `call_answer` | `callId` | `TelecomManager.acceptRingingCall()`, only while the call is `ringing` (Android 8+). |
| `call_reject` | `callId` | `TelecomManager.endCall()` while `ringing` (Android 9+). |
| `call_hangup` | `callId` | `TelecomManager.endCall()` while `offhook` (Android 9+). |

`reply` is a JSON string, any Unicode, max 4096 characters. There is no shell
quoting involved. The desktop also refuses locally (as `bad_request`) a `key`
over 1024 characters, an `index` outside 0..1000 and a `callId` that does not
match `[A-Za-z0-9_.-]{1,64}`.

Example:

```json
{"v":2,"type":"notification_action","id":"d-17","key":"0|com.example.chat|2020|thread-7|10234","index":0,"reply":"On my way \"now\" 👍","postTime":1760000000000}
```

### result (phone to desktop)

```json
{"v":2,"type":"result","id":"d-17","ok":true}
{"v":2,"type":"result","id":"d-17","ok":false,"error":"not_found","detail":"notification no longer active"}
```

`error` values sent by the phone: `bad_request`, `not_found` (key or call gone,
or the call is not in the expected state), `stale`, `no_action` (index out of
range or no `actionIntent`), `no_reply_input`, `not_dismissable`, `send_failed`
(`PendingIntent.CanceledException` or the OS refused), `permission_denied`,
`unsupported` (API level too low, no telecom service, or an unknown command
type). `rate_limited` is reserved: the desktop has a text for it but the
current Android app never sends it.

Errors that the **desktop** produces itself, with the same `result` shape for its
callbacks: `not_connected` (the command channel is down; no command is queued
and the desktop sends a `connect` broadcast, at most once per 10 s, to wake the
app), `timeout` (no `result` after 5 seconds, 3 seconds for call commands),
`closed` (the socket closed while the command was pending), plus the local
`bad_request` and `send_failed` above.

The desktop shows the failure to the user. When the WebSocket is down it
disables the actions in its UI; it does not queue commands.

### launch_on_display (phone to desktop) [v2, additive]

FUP Desktop (the shell the phone app draws on a scrcpy virtual display) cannot
start activities on a display that the shell user created, so it asks the
desktop to do it. This is the only **request** that goes from the phone to the
desktop; the desktop runs
`adb -s <serial> shell am start --display <displayId> -n <package>/<activity>`.

```json
{"v":2,"type":"launch_on_display","id":"p-123456789","package":"com.example.app","activity":"com.example.app.MainActivity","displayId":7}
```

| Field | Rule |
|-------|------|
| `package` | Package id: dotted name, each part `[A-Za-z][A-Za-z0-9_]*`, at least two parts (the same check as every package id on the desktop). |
| `activity` | Class name, absolute (`com.example.app.MainActivity`) or relative to the package (`.MainActivity`); at most 200 characters, parts `[A-Za-z_][A-Za-z0-9_]*` separated by `.` or `$`. |
| `displayId` | Integer greater than 0. A missing or non-integer value counts as `-1`. |
| `id` | Optional string. The desktop answers only when it is present (the Android client always sends `p-<nanoTime>`). |

The message is valid only after the `hello` handshake; before it the desktop
closes the socket with `4400`.

Reply (only when `id` is a string), same `result` shape as the commands but
without `detail`:

```json
{"v":2,"type":"result","id":"p-123456789","ok":true}
{"v":2,"type":"result","id":"p-123456789","ok":false,"error":"bad_display"}
```

The desktop checks, in this order, and answers with the first failing one:

| `error` | When |
|---------|------|
| `no_desktop` | The device has no FUP Desktop window running (no scrcpy process for the virtual desktop, or it is not running). |
| `bad_display` | `displayId` is not greater than 0, or it is not the display id that scrcpy reported for **this device's own** FUP Desktop window. The desktop never starts activities on other displays. |
| `bad_request` | `package` or `activity` fails the checks above. |

`ok:true` means only that the `adb` command was started: the desktop does not
wait for it or read its output, so a missing or non-exported activity is not
reported. The Android client does not use the reply: by reading
`CommandSocket.kt` (not run), it treats the `result` as an unknown command and
answers `result {ok:false, error:"unsupported"}`
with the same `id`; the desktop drops that answer because it has no pending
command with that id).

### Call events (phone to desktop)

```json
{
  "v": 2,
  "type": "call_state",
  "state": "ringing",
  "direction": "incoming",
  "number": "+15551234567",
  "displayName": "Alice",
  "callId": "b0c1d2e3",
  "timestamp": 1760000000000
}
```

| Field | Rule |
|-------|------|
| `state` | `ringing`, `offhook` or `idle`. |
| `direction` | `incoming`, `outgoing` or `unknown` (the app started in the middle of a call). |
| `number` | May be `""` (hidden number, or `READ_CALL_LOG` not granted). The desktop keeps at most 64 characters. |
| `displayName` | `""` unless `READ_CONTACTS` is granted and the number matches a contact. The desktop keeps at most 256 characters. |
| `callId` | 8 hex characters generated on Android when a call session starts (first `ringing`, or first `offhook` for outgoing) and kept until `idle`; the `idle` event carries the id of the call that ended. It is not a Telecom id. The desktop uses it only to correlate commands and ignores one that does not match `[A-Za-z0-9_.-]{1,64}`. |
| `timestamp` | Epoch ms on the phone. |

Android tracks a single call session: while a call is `offhook`, a second
incoming call (call waiting) is not reported. Repeated callbacks are
de-duplicated.

Desktop behavior: show a "ringing" panel with caller and Answer/Reject buttons;
switch to the in-call panel on `offhook`; show the duration and close on `idle`.
The duration clock starts when the desktop first sees the `offhook` event, not on
the phone. If the WebSocket drops during a call, the panel stays and the
reconnect snapshot decides; no snapshot within 3 seconds means the call is over.

Runtime permissions (all dangerous, grantable from the desktop):

```
adb -s <serial> shell pm grant org.santech.fup android.permission.READ_PHONE_STATE
adb -s <serial> shell pm grant org.santech.fup android.permission.READ_CALL_LOG
adb -s <serial> shell pm grant org.santech.fup android.permission.READ_CONTACTS
adb -s <serial> shell pm grant org.santech.fup android.permission.ANSWER_PHONE_CALLS
```

On every connect (`Device::connectDevice`, before the `pair` broadcast) the
desktop also runs these grants by itself, in one `adb shell` call, together with
`POST_NOTIFICATIONS`, `READ_EXTERNAL_STORAGE` and `READ_MEDIA_IMAGES` (for the
wallpaper), `cmd notification allow_listener
org.santech.fup/org.santech.fup.NotificationService` and
`cmd deviceidle whitelist +org.santech.fup`. Failures are ignored (some ROMs
refuse a grant), so the "Call permissions" dialog remains the fallback.

Each is optional: without `READ_PHONE_STATE` no events; without `READ_CALL_LOG`
no number; without `READ_CONTACTS` no name; without `ANSWER_PHONE_CALLS`
commands return `permission_denied`. Android reports the current state in
`POST /hello` `capabilities.calls`.

**After a grant the phone needs a `connect` broadcast.** The call monitor is
registered when the app refreshes its permissions, which happens on `/hello`,
`pair` and `connect`; a plain `pm grant` does not trigger it. The desktop's
"Call permissions" dialog therefore sends `connect` right after the four
grants succeed (without the 10 s throttle of the automatic wake). If the grants
were done by hand outside FUP, send `connect` yourself or reconnect the phone.

Call audio: see the decisions document. The contract does not carry audio.

## Desktop-to-Phone: ADB broadcast (bootstrap channel) [v1 + v2]

Unchanged from v1: `adb shell am broadcast -a android.intent.action.VIEW
-n org.santech.fup/org.santech.fup.BroadcastReceiver --es action <X>
--es deviceId <serial>`, protected by `android.permission.DUMP`. v1 actions
(start/stop service, get launchers, package info, launch, notification status,
notification access request) keep their `fup:` names.

v2 adds:

| `action` | Extras | Purpose |
|----------|--------|---------|
| `pair` | `token`, `contract` (int) | Store the token, send `/hello`, open the WebSocket once accepted. |
| `unpair` | none | Clear token, close the WebSocket, cancel pending hello retries. (Sent by the desktop "Unpair" action before it clears its own state.) |
| `connect` | none | Close the WebSocket, refresh the call monitor and re-send `/hello`, which reopens the WebSocket (wake after process death, replug or a permission grant). |

Extra values must be limited to `[A-Za-z0-9._-]` so no shell quoting is
needed. Free text (reply text) never goes through this channel. Debug builds of
the Android app also accept the action `debug_post_notification` (a QA test
notification); release builds ignore it like any unknown action.

## Desktop Routes [v1]

`GET /` and `GET /about` return a plain-text `200 OK` response. `OPTIONS`
requests without `Origin` return `204 No Content` (no CORS headers, see above).
These routes are intended for diagnostics; the Android client uses the POST
endpoints above.

## Device identity (no endpoint)

The contract has **no endpoint or message that carries the name, brand or model
of the phone**. The desktop reads them itself over `adb` every time the device
connects (`Device::refreshIdentity`): one `adb -s <serial> shell` call that
prints `settings get global device_name` and the properties
`ro.product.manufacturer`, `ro.product.brand`, `ro.product.model` and
`ro.product.marketname` (falling back to `ro.product.vendor.marketname` and
`ro.config.marketing_name`). The value `null` counts as empty. A failed call
leaves the previous identity unchanged.

The desktop uses it to pick the shown name (a name the user typed, then the
phone's `device_name`, then the model, then the serial), to look up the brand
logo, and to name the native launcher folder. `POST /hello` does not repeat it:
its `appVersion` and `sdk` fields are parsed and then ignored by the desktop,
which does not show them. The device is always addressed by its adb serial (the
`deviceId` header).

## Port Forwarding Setup

```bash
# Desktop listens on localhost:44333 (HTTP) and localhost:44334 (WebSocket).
# ADB reverse forwarding exposes those listeners to Android's localhost.
adb reverse tcp:44333 tcp:44333
adb reverse tcp:44334 tcp:44334

# Verify
adb reverse --list
```

`adb reverse` rules are lost when the device disconnects or the adb server
restarts. The desktop re-creates both on every device connect.

## Protocol Limits and Errors

- Request headers are limited to 64 KiB (`431` above that).
- Request bodies are limited **per endpoint** (checked against `Content-Length`):
  `/launcher-icon` and `/wallpaper` 1 MB, `/notification` and `/launchers`
  512 KB, every other route (`/hello`, `/notifStatus`) 16 KB. Above the limit:
  `413`.
- An incomplete request times out after 10 seconds.
- At most 16 simultaneous HTTP connections; the extra ones get `503 Service
  Unavailable` with `Retry-After: 1` and are closed.
- The server closes the connection after one response (HTTP).
- The `Host` header must be local (`400` otherwise). `Transfer-Encoding` is
  rejected with `501` and `Expect` with `417`.
- Any request with an `Origin` header (including `OPTIONS`) gets `403`.
- WebSocket messages are limited to 64 KiB.
- `400 Bad Request` is returned for malformed request syntax, JSON, or bodies.
- `401 Unauthorized` is returned for a missing or wrong token (v2).
- `403 Forbidden` is returned for a request with `Origin`.
- `404 Not Found` is returned for unknown routes and devices.
- `405 Method Not Allowed` is returned for unsupported methods.
- `413 Payload Too Large` is returned for oversized requests.
- `429 Too Many Requests` is returned from the 10th authentication failure in a
  minute for a device (v2); a valid token is never blocked.
- `503 Service Unavailable` is returned when the connection cap is reached.

## JSON Field Conventions

- Field names use camelCase only where defined by the existing Android payload;
  launcher and notification payloads retain their existing uppercase fields.
  New v2 fields (`key`, `postTime`, `isGroupSummary`, `actions`, WebSocket
  messages) use camelCase.
- Timestamps are Unix epoch milliseconds when present.
- Launcher icons are base64-encoded PNG data.
- Empty strings are used instead of null for optional fields.

## Versioning

- v1 had no explicit version. v2 is announced with `X-FUP-Contract: 2`.
- New fields should be additive; unknown fields and message types are ignored.
- Breaking changes require coordination between desktop and Android updates
  and a new contract number.

## Install over Wi-Fi (phone without adb)

- Desktop → phone, WebSocket command `install_package {share, size, sha256, name}`; the phone answers `result` at once
  (`ok`, or `needs_permission`, `bad_request`).
- Phone → desktop, HTTP `GET /v2/package/<share>` (`share` = 32 hex chars, valid 60 min, served by `PackageShare`): the phone streams the
  file into a PackageInstaller session and checks size and SHA-256.
- Phone → desktop, WebSocket event `install_state {share, state, error?}` with `state` = `downloading` | `confirm` | `done` | `failed`
  (`error`: `needs_permission`, `checksum`, or the system message). Android asks the user to confirm unless the app may install silently;
  the "install unknown apps" permission of FUP is needed once. Only `.apk`: a `.aab` needs adb (bundletool adapts it to the phone).
- Companion versionCode 21. `FUP_FORCE_WIFI_INSTALL=1` makes the desktop use this path for any phone (QA).

The companion asks for "display over other apps" (`SYSTEM_ALERT_WINDOW`) so Android lets it open the installer dialog by itself
(updates and files sent over Wi-Fi). Over adb the desktop grants it with the other permissions; a phone without adb gets a
notification as the fallback and the desktop shows a hint. versionCode 22.

## The helper app is kept up to date

On every connection (`connectDevice`, `resumeHelper`) the desktop installs the companion when missing and updates it when the
shipped `fup.apk` has a higher versionCode (`adb install -r`). A phone linked only over Wi-Fi is offered the update in the
`/hello` answer and downloads it itself (`CompanionUpdater`).
