# OTP detection, copy action, and auto-copy settings

## Goal

When FUP receives an OTP notification, let the user copy only the detected code and optionally copy it automatically. Provide global and per-device controls. Detection and extraction stay local; notification text is never sent to an external classifier.

## Product decisions

- Manual Copy and auto-copy put only the extracted code—not the full notification—in the desktop clipboard.
- Auto-copy is enabled by default globally. Per-device configuration inherits the global value until explicitly turned on or off.
- Copied text remains in the clipboard until replaced; FUP does not clear it later.
- Detection applies to notifications from any app. It is not limited to SMS or a fixed sender allowlist.
- Manual Copy is available in FUP popup cards and native notifications on macOS, Windows, and Linux. Auto-copy works independently of the visible notification style.
- If a native notification service cannot offer actions, show the FUP popup for that OTP so the manual Copy action remains available.

## Local detector

Create one reusable desktop detector used for every notification route. It consumes app package/name, `MSG`, `PKGNAME`, category/channel, and an optional v2 `otpContext` string. Android builds `otpContext` from notification title, ticker text, `EXTRA_TEXT`, `EXTRA_BIG_TEXT`, and inbox text lines when available; cap it at 8 KiB. Existing visible fields stay unchanged, and older clients may omit `otpContext` without breaking detection. Do not log or persist the extracted code.

The detector uses candidate extraction plus a local confidence score rather than a single regex:

- Recognize common numeric codes (3–10 digits) and alphanumeric codes (4–12 characters), allowing internal spaces or hyphens such as `123 456`, `123-456`, and `A7B-92C`.
- Use context terms and phrases near a candidate: OTP/one-time code, verification, authentication, sign-in/login, security code, passcode/PIN, “enter/use this code”, expiry notices, and “do not share” warnings. Include common cue vocabulary in English, Spanish, Portuguese, French, German, and Italian, and keep the vocabulary easy to extend.
- Add positive weight for a credential-like message structure and reduce confidence for contexts associated with order/reference/tracking numbers, phone numbers, dates, invoices, transactions, and amounts.
- Normalize the copied candidate by trimming surrounding punctuation and whitespace while preserving meaningful characters inside the code.

Confidence behavior:

- **High:** exactly one candidate, no strong negative signal, and either an OTP-specific cue within 40 characters of the candidate or two independent credential cues in the message (for example, an instruction to enter a code plus an expiry warning). Show Copy and auto-copy if enabled and fresh.
- **Medium:** one code-shaped candidate with at least one generic credential cue such as “code”/“código”, but not enough evidence for High. Show Copy for explicit user choice; do not auto-copy.
- **Multiple candidates:** do not auto-copy. The manual Copy action copies the highest-scored candidate, as requested.
- **Low/no candidate:** no Copy action and no auto-copy.
- A strong negative cue (order/reference/tracking number, phone number, date, invoice, transaction or amount context) prevents High confidence.

## Auto-copy timing and deduplication

- Auto-copy only when the notification is newly received, has a valid `postTime` within two minutes, and meets the High-confidence rule. Old active notifications received after reconnect, legacy notifications without a timestamp, and stale OTPs do not auto-copy; a manual Copy action can still be offered if a candidate is plausible.
- Do not copy again when an existing notification is updated with the same code. A changed code can auto-copy once if the notification remains fresh and still meets the High-confidence rule.
- The effective setting is global unless a per-device override is present. A device set to Off suppresses auto-copy even when the global setting is On; a device set to On can enable it when the global setting is Off.

## Settings and clipboard behavior

- Add a global **Automatically copy OTP codes** checkbox in desktop Settings, default On.
- Add a per-device **OTP auto-copy** selector with **Use global**, **On**, and **Off** to the device's Notifications and calls settings page. The default is **Use global**.
- Manual Copy remains available when auto-copy is Off.
- Use the desktop clipboard directly. The code is not written to QSettings, logs, analytics, or a cache. Show a short “Copied” confirmation in FUP popups; a native notification action should complete locally and must not invoke an Android notification action.

## Notification action surfaces

- FUP popup cards get a local **Copy** button when the detector finds a plausible candidate. This is separate from buttons supplied by Android.
- macOS uses the existing `UNUserNotificationCenter` action path. Use a distinct local action identifier so it cannot be confused with an Android action index.
- Windows uses an action-capable Windows toast backend; Linux uses the Freedesktop Notifications D-Bus action capability. Current `QSystemTrayIcon::showMessage` remains suitable only as a passive fallback, not as the primary native action surface.
- Where an OS limits visible buttons, reserve one action for Copy and retain Android-provided actions within the remaining platform limit; the FUP popup retains the complete available action list.
- On Linux, detect whether the notification server supports actions. If not, route OTP notifications to the FUP popup with Copy. Use the same fallback when a Windows native toast backend is unavailable.

## Failure and privacy behavior

- A low-confidence or ambiguous OTP is never auto-copied. False positives are reduced by combining code shape, nearby credential context, and negative-context scoring.
- If clipboard writing fails, leave the notification visible and show a failure indication; do not retry in a loop.
- If a native notification action cannot be registered or delivered, use the FUP popup fallback for OTP notifications.
- The detector runs locally. No notification text or OTP is sent to a remote service, logged, or persisted beyond the existing active-notification lifecycle.

## Scope

- Desktop: detector, candidate/confidence result, clipboard operation, global and per-device settings, popup action, macOS native action integration, Windows toast actions, Linux D-Bus notification actions/capability fallback.
- Android: expose enough notification text for local detection (including expanded text where available) through optional contract fields; no OTP parsing or clipboard permission is added on the phone.
- Localization: add English and Spanish strings for settings, Copy, copied/failed feedback, and per-device inheritance options.

## Acceptance criteria

- Manual Copy places only the selected OTP candidate on the desktop clipboard.
- With auto-copy enabled, a fresh unique high-confidence code is copied once; stale, replayed, low-confidence, and ambiguous notifications are not auto-copied.
- A manual action remains available for plausible candidates even if auto-copy is disabled.
- Global default is On; per-device Use global/On/Off resolves as specified.
- Copy is available from FUP popups and native macOS/Windows/Linux notifications, with a popup fallback when the native server lacks actions.
- OTP text remains local and is not logged or persisted by the new detector.
