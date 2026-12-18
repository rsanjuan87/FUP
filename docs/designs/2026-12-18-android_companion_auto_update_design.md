# Android companion app updates on device connection

> **Decision 2026-12-18:** updates happen only over adb, silently, when the phone is connected. The Wi-Fi flow below (authenticated download, notification, package installer, `REQUEST_INSTALL_PACKAGES`) was built, verified and then removed at the user's request. Phones paired only over Wi-Fi are not updated until they connect with adb.

## Goal

Keep the FUP Android companion app on connected phones at the newest compatible version, whether the phone connects by USB/ADB or through FUP's Wi-Fi pairing. Use the APK shipped with desktop downloads as the authoritative update source, with a private local cache on the desktop.

## Non-goals

- Do not silently install over FUP Wi-Fi. Android's package installer must show the update and require the user to confirm it.
- Do not uninstall the existing app to work around a signature mismatch; preserve its data and report the failure.
- Do not downgrade an installed companion app if the desktop package is older.
- Do not update apps other than `org.santech.fup`.
- Do not bypass Android or OEM install restrictions. If ADB cannot set the install AppOp, use the Android Settings flow.

## Architecture and data flow

### APK packaging and desktop cache

- Each downloadable desktop distribution includes the matching companion `fup.apk` and a small metadata file generated from the Android build. Metadata includes package ID, `versionCode`, `versionName`, `minSdk`, and SHA-256.
- At desktop startup, FUP validates the packaged APK against that metadata and atomically syncs it into a private companion-app cache under the desktop's application data directory. When the packaged version changes, the cache is replaced only after validation succeeds.
- A missing or invalid APK is reported in the desktop log/status. It does not prevent the desktop app from opening, but companion installation/update is unavailable until a valid asset is present.
- Release downloads must contain an APK signed with the same stable certificate used for previously shipped companion versions. Local development packages may continue using a debug APK; attempts to update an app signed with another key fail without uninstalling it.

### Compatibility and version detection

- Compare numeric Android `versionCode`, not `versionName`, to decide whether an update is needed.
- Include the companion `versionCode` in the existing `/hello` payload; retain the already-sent Android SDK value on the desktop. On USB/ADB, the desktop may also query package state when the companion has not yet completed its handshake.
- Update only when the cached APK's `versionCode` is greater than the installed version and its `minSdk` is no greater than the device SDK. The current app has `minSdk 24`; future APK variants must choose a compatible artifact from their metadata rather than assuming every device can use the same APK.
- If the app is missing, keep the current first-install behavior using the cached APK. If it is current or newer, do nothing.

### USB/ADB flow

1. On device connection, compare the installed companion against the validated cache.
2. If the app is missing or older, run `adb install -r` with the cached APK. This keeps app data and lets Android reject an incompatible signature or platform level.
3. Declare `android.permission.REQUEST_INSTALL_PACKAGES` in the companion manifest. After successful install/update, attempt to set it for `org.santech.fup` with `adb shell appops set org.santech.fup REQUEST_INSTALL_PACKAGES allow`; verify the resulting AppOp where supported. This is an AppOp operation, not a `pm grant` runtime permission.
4. If the command is rejected, retain the installed app and let its Wi-Fi update flow direct the user to Android's per-app unknown-app-sources setting.

### FUP Wi-Fi flow

1. The desktop sees the companion version/SDK in the authenticated FUP connection and determines that a compatible update exists.
2. The desktop exposes the cached APK through an authenticated, bounded download route. The companion downloads it to app-private storage; do not send the APK as a large Base64 WebSocket command.
3. The companion verifies the package metadata/hash. On Android 8.0/API 26 and later, it checks `PackageManager.canRequestPackageInstalls()`; on Android 7.x/API 24–25, it uses the legacy unknown-sources setting/installer result.
4. If install permission is missing, show a notification/action that opens `Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES` for FUP on Android 8.0/API 26 and later. On Android 7.x/API 24–25, direct the user to the legacy global “Unknown sources” setting instead. Re-check permission when the user returns.
5. When allowed, open Android's package installer for the cached APK using an app-private `FileProvider` URI and a read grant. The user confirms the update; Android enforces signing-key compatibility. The companion reconnects after the package installer replaces it.

## User experience and failure handling

- USB/ADB update: show the install result in the existing connection/status feedback. Wi-Fi update: show a clear notification with an action to review/install the available update.
- Do not repeat the same Wi-Fi update notification continuously while the device remains connected. Retry after a failed transfer/install or a later device connection.
- For an unavailable/corrupt cache, incompatible `minSdk`, signature mismatch, disabled unknown-source setting, or rejected ADB AppOp, keep the current installation and tell the user what action is needed. No automatic uninstall or downgrade.
- The first-run desktop onboarding copy must not hard-code the number of tools. Replace “Two small tools” and “two small tools” with count-neutral wording such as “Tools to get started” and “FUP uses supporting tools to connect to your phone and display its apps. It can download what it needs, or use tools already installed on this computer.” Update the corresponding English and Spanish catalogs and design copy.
- Localize the Android onboarding navigation buttons: English `Back` / `Skip`; Spanish `Atrás` / `Omitir`. Replace the existing `Skip for now` string with `Skip`; use Android string resources rather than hard-coded labels.

## Scope of implementation

- Desktop: package/cache validation, APK metadata handling, installed-version detection, ADB install/AppOp attempt, authenticated APK download route, device-update status.
- Android: handshake versionCode, authenticated download, private APK validation/storage, permission/settings handoff, user-confirmed package installer flow, strings/notification behavior, and localized onboarding button resources.
- Packaging/docs: include the release-signed APK and metadata in desktop downloadable artifacts; update the first-run copy and installation documentation.

## Acceptance criteria

- First desktop startup seeds or refreshes the local APK cache from the packaged asset; invalid/missing assets are reported without blocking desktop launch.
- USB/ADB connection installs a missing or older compatible companion, preserves its data, and attempts the requested AppOp without uninstalling on failure.
- FUP Wi-Fi connection can transfer an update and reach Android's installer; when permission is missing it opens the per-app Settings flow, and installation still requires user confirmation.
- Current/newer or incompatible phones are not downgraded or repeatedly prompted.
- Desktop first-run onboarding and its translations describe tools without a fixed count.
- Android onboarding reads localized resources for `Back` / `Atrás` and `Skip` / `Omitir`; no locale displays “Skip for now”.
