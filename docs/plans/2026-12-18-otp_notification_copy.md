# OTP Notification Copy Implementation Plan

> **For agentic workers:** Use `mobiai-mobile-executing-plans-with-subagents` (recommended) or `mobiai-mobile-executing-plans` to implement this plan task-by-task. Steps use checkbox syntax for tracking.

**Goal:** Add local OTP detection, manual Copy actions, and global/per-device auto-copy settings across desktop notification surfaces.

**Architecture:** Keep detection in a standalone Qt C++ helper, add `otpContext` to Android notification payloads, and let every desktop route call the same detector/clipboard result. Integrate local actions into FUP popups and macOS categories; add a Windows Toast action backend and Linux notification action backend only as platform-specific adapters.

**Tech Stack:** Qt 5.15 C++17, macOS UNUserNotificationCenter, Android Kotlin/JSONObject, Windows WinRT/native toast libraries already available in the project toolchain, Linux Freedesktop Notifications D-Bus APIs.

**Platform:** Android companion + cross-platform desktop

---

## Scope boundary

This plan implements the approved design only. It does not add remote AI, persist OTP values, clear clipboard contents automatically, or make OTP detection a phone-side permission. Native action support is platform-specific: macOS is built first, then Windows and Linux, with popup fallback.

## Existing files to preserve

- `app/notificationhelper.{h,cpp}`: notification payload parsing and routing.
- `app/notification_popup.{h,cpp}`: FUP popup card/actions.
- `app/mac_notifications.{h,mm}`: macOS native notification actions.
- `app/config.{h,cpp}`: global and per-device settings.
- `app/configdialog.{cpp,h}`: global Settings UI.
- `app/device_settings_panel.{cpp,h}`: per-device Settings UI.
- `server/app/src/main/java/org/santech/fup/MsgHelper.kt`: Android notification text payload.

## TDD test location

Qt desktop has no existing test target. Add a small standalone unit executable to `app/tests/otp_detector_test.cpp` and add `app/tests/FUP_tests.pro` as the minimal test harness. Android unit coverage may be added only for payload/context extraction if the implementation introduces Android helper logic.

### Task 1: OTP detector contract and red tests

**Files:**
- Create: `app/otp_detector.h`
- Create: `app/otp_detector.cpp`
- Create: `app/tests/otp_detector_test.cpp`
- Create: `app/tests/FUP_tests.pro`
- Test: `app/tests/otp_detector_test.cpp`

- [ ] **Step 1: Add failing detector tests**

Create `app/tests/otp_detector_test.cpp` with cases for numeric OTP, Spanish code, hyphenated code, alphanumeric code, order number rejection, phone number rejection, multiple candidates with the highest-scored result, stale time handling outside the detector, and fresh update deduplication outside the detector.

```cpp
#include <cassert>
#include <QString>
#include "../otp_detector.h"

int main()
{
    OtpResult r = OtpDetector::detect(
        "Security",
        "Your verification code is 482 915. It expires in 10 minutes.");
    assert(r.confidence == OtpConfidence::High);
    assert(r.code == QStringLiteral("482915"));

    r = OtpDetector::detect("Bank", "Your order 483921 is being processed.");
    assert(r.confidence == OtpConfidence::Low);

    r = OtpDetector::detect("Login", "Use 123456 or 654321 to verify your login.");
    assert(r.confidence == OtpConfidence::Multiple);

    r = OtpDetector::detect("Cuenta", "Tu código de verificación es A7B-92C");
    assert(r.confidence == OtpConfidence::High);
    assert(r.code == QStringLiteral("A7B92C"));

    r = OtpDetector::detect("Shipping", "Call 5551234567 for tracking 872634");
    assert(r.confidence == OtpConfidence::Low);
    return 0;
}
```

Create `app/tests/FUP_tests.pro`:

```qmake
QT += core
CONFIG += console c++17 testcase
CONFIG -= app_bundle
TEMPLATE = app
TARGET = otp_detector_test
SOURCES += otp_detector_test.cpp ../otp_detector.cpp
HEADERS += ../otp_detector.h
```

- [ ] **Step 2: Run the test and verify it fails**

Run:

```bash
mkdir -p /private/var/folders/0m/35txw9ld0w9b6dd_45px5x340000gn/T/opencode/fup-otp-test
cd /private/var/folders/0m/35txw9ld0w9b6dd_45px5x340000gn/T/opencode/fup-otp-test
$(brew --prefix qt@5)/bin/qmake /Users/san/Projects/FUP/app/tests/FUP_tests.pro
make -j"$(sysctl -n hw.ncpu)"
./otp_detector_test
```

Expected: compile failure because `otp_detector.h`/`OtpDetector` do not exist yet.

- [ ] **Step 3: Implement the minimal detector**

Create `otp_detector.h` with the public result contract:

```cpp
#ifndef OTP_DETECTOR_H
#define OTP_DETECTOR_H

#include <QString>
#include <QStringList>

enum class OtpConfidence { Low, Medium, High, Multiple };

struct OtpResult {
    OtpConfidence confidence = OtpConfidence::Low;
    QString code;
};

class OtpDetector
{
public:
    static OtpResult detect(const QString &title, const QString &body);
};

#endif
```

Implement local candidate extraction and scoring in `otp_detector.cpp`. Remove separators only for the returned code. Keep the message in memory only; never persist or log it.

- [ ] **Step 4: Run tests and verify green**

Run the command from Step 2 again.

Expected: `./otp_detector_test` exits successfully with no output.

- [ ] **Step 5: Expand detector tests for many cases**

Add passing cases for: numeric OTP separated by hyphen/space, 6-digit code with a code/verification cue, lowercase `o/t/p` text, Portuguese, French, German, Italian, alphanumeric code, expiry warning, phone number negative, order/reference/tracking negative, duplicate candidate, and punctuation normalization.

Run the test and verify it remains green.

### Task 2: Notification payload context

**Files:**
- Modify: `server/app/src/main/java/org/santech/fup/MsgHelper.kt`
- Modify: `app/notificationhelper.h`
- Modify: `app/notificationhelper.cpp`

- [ ] **Step 1: Add Android `otpContext` extraction test**

Add an Android unit test if the Android test stack is configured. If no pure helper exists, extract `notificationOtpContext(notification, tickerText, extras)` into a standalone Kotlin object and test that it combines title, big text, text lines, and caps 8 KiB. No OTP values are logged.

- [ ] **Step 2: Verify the test fails**

Run:

```bash
cd /Users/san/Projects/FUP/server
./gradlew testDebugUnitTest
```

Expected: compile failure or assertion failure because `notificationOtpContext` or the payload field does not exist.

- [ ] **Step 3: Implement Android context collection**

In `MsgHelper.kt`, collect title plus available ticker/text/big-text/inbox lines and add `.put("otpContext", contextText.take(8192))` to the v2 notification JSON. Do not replace `MSG`, `PKGNAME`, or legacy fields.

- [ ] **Step 4: Add desktop payload field**

In `NotificationHelper::Entry`, add:

```cpp
QString otpContext;
```

Parse `otpContext` into `entry.otpContext` in `handleElement()`, with `kMaxOtpContextLength = 8192` and plain-text sanitation already used for notification text.

- [ ] **Step 5: Run Android and desktop checks**

Run Android unit tests and rebuild desktop with the existing shadow-build command.

Expected: Android tests pass; desktop compiles.

### Task 3: Global and per-device settings

**Files:**
- Modify: `app/config.h`
- Modify: `app/config.cpp`
- Modify: `app/configdialog.{h,cpp}`
- Modify: `app/device_settings_panel.{h,cpp}`
- Modify: `app/FUP_en_US.ts`
- Modify: `app/fup_es.ts`

- [ ] **Step 1: Add failing configuration checks**

Add a small test-only C++ assertion program or add assertions to the existing detector harness for:

- global default `ui/otpAutoCopy` is On;
- missing per-device override resolves to global;
- device `on` overrides global Off;
- device `off` overrides global On;
- clearing a device override restores inheritance.

- [ ] **Step 2: Verify fail**

Run the test harness after adding the unresolved calls.

Expected: compile failure or assertion failure for missing OTP methods.

- [ ] **Step 3: Implement configuration methods**

In `Config`, add:

```cpp
bool otpAutoCopy();
void setOtpAutoCopy(bool enabled);
bool otpAutoCopy(const QString &deviceId);
void setOtpAutoCopy(const QString &deviceId, const QString &mode);
```

Use key `ui/otpAutoCopy` for the global setting and `deviceSettings/<encoded-device>/otpAutoCopy` for `"global"`, `"on"`, or `"off"`.

- [ ] **Step 4: Add global UI**

In `ConfigDialog::buildPopupSettings()`, add a checkbox labeled “Automatically copy OTP codes” / “Copiar códigos OTP automáticamente” and save it in `accept()`.

- [ ] **Step 5: Add per-device UI**

In `DeviceSettingsPanel::buildAlertsPage()`, add a combo:
- Use global / Usar global
- On / Activado
- Off / Desactivado

Bind it to `otpAutoCopy` with a missing override resolved to `"global"`.

- [ ] **Step 6: Verify settings build and behavior**

Run the desktop build and settings test harness.

Expected: settings compile and resolution assertions pass.

### Task 4: FUP popup manual Copy and auto-copy

**Files:**
- Modify: `app/notificationhelper.h`
- Modify: `app/notification_popup.{h,cpp}`
- Modify: `app/mainwindow.cpp`
- Modify: `app/notificationhelper.cpp`

- [ ] **Step 1: Add failing popup/action test**

Add detector integration assertions: `Entry` with a High OTP produces a Copy action result and fresh auto-copy eligibility; low/medium/multiple produce no auto-copy; manual copy result returns exactly one normalized code.

- [ ] **Step 2: Verify fail**

Run the detector/entry integration test.

Expected: missing integration methods or assertion failure.

- [ ] **Step 3: Add detected fields to `Entry`**

Store only derived detector output, not the OTP itself across persistence:

```cpp
OtpResult otp;
```

Compute it transiently in `NotificationHelper::handleElement()` and when `Entry` is updated.

- [ ] **Step 4: Add Copy button**

In `NotificationCard::rebuildActions()`, append a local button only if `entry.otp.confidence` is Medium, High, or Multiple. Reserve local Copy beside Android-provided actions. On click, copy `entry.otp.code` with `QGuiApplication::clipboard()` and show “Copied” or “Could not copy”.

- [ ] **Step 5: Add auto-copy on fresh post**

In `MainWindow` notification delivery, when `isUpdate == false`, the effective per-device setting is On, and the entry has exactly one High candidate less than two minutes old, copy it once. Track deduplication by notification identity and normalized code in memory.

Do not auto-copy on stale/replayed notifications or unchanged updates.

- [ ] **Step 6: Verify desktop build and manual behavior**

Build the desktop app and run the focused OTP fixture in a notification payload. Verify popup Copy, settings resolution, and clipboard text.

### Task 5: macOS native Copy action

**Files:**
- Modify: `app/mac_notifications.h`
- Modify: `app/mac_notifications.mm`
- Modify: `app/mainwindow.cpp`

- [ ] **Step 1: Add failing action-routing assertion**

In a desktop logic test or Objective-C++ test, verify that an OTP local action uses a distinct identifier and never calls `Device::notificationAction()`.

- [ ] **Step 2: Verify fail**

Build the test or macOS target.

Expected: the local action identifier/action routing does not exist yet.

- [ ] **Step 3: Implement macOS local action**

Append a local Copy action to native category registration with identifier prefix `fup-copy:` and local code in an internal action mapping. Do not overload the Android action index namespace.

- [ ] **Step 4: Route the action locally**

In `MainWindow`, handle `MacNotifications::actionReceived()` first: if it is the Copy identifier, write the mapped code to `QGuiApplication::clipboard()` and remove/leave the native notification as configured by macOS; otherwise preserve current Android action behavior.

- [ ] **Step 5: Verify macOS build**

Build the macOS app and run a native OTP fixture.

Expected: the native notification exposes Copy and clicking it copies only the code.

### Task 6: Windows native Copy action

**Files:**
- Create: `app/native_notification_action_win.{h,cpp}`
- Modify: `app/FUP.pro`
- Modify: `app/mainwindow.cpp`

- [ ] **Step 1: Add failing Windows adapter contract**

Define a platform adapter with `postOtp()` and `copyActionRegistered`; add compile-only or unit assertions for registration and callback dispatch.

- [ ] **Step 2: Verify fail**

Build a Windows-targeted project if the environment supports it; otherwise create the compile contract in the desktop build and record the platform limitation.

Expected: missing adapter source or unresolved symbols.

- [ ] **Step 3: Implement Windows toast adapter**

Implement a minimal WinRT toast/XML backend that adds a `Copy` action and invokes the local clipboard handler. If toast activation cannot be registered or its toolchain is unavailable, return unavailable and force FUP popup fallback.

- [ ] **Step 4: Connect fallback and callback**

In `MainWindow` native OTP routing, use the adapter only when available and return `Route::Popup` for OTP when unavailable.

- [ ] **Step 5: Verify**

Build on Windows or run compile-only verification. Verify no action reaches the Android notification command path.

### Task 7: Linux native Copy action

**Files:**
- Create: `app/native_notification_action_linux.{h,cpp}`
- Modify: `app/FUP.pro`
- Modify: `app/mainwindow.cpp`

- [ ] **Step 1: Add failing Linux adapter contract**

Define capability detection and `postOtp()`; add a compile-level test for action capability and fallback.

- [ ] **Step 2: Verify fail**

Build Linux target or compile source contract.

Expected: missing adapter source or unresolved symbols.

- [ ] **Step 3: Implement Freedesktop action backend**

Query the notification server for action support. Register a `copy` action and call the local clipboard handler when activated. Implement passive fallback for servers that expose no action support.

- [ ] **Step 4: Connect fallback**

Route OTP native notifications to FUP popup when server capability is false or registration fails.

- [ ] **Step 5: Verify**

Build Linux target or run compile-only verification.

### Task 8: Android and localization finish

**Files:**
- Modify: `server/app/src/main/res/values/strings.xml`
- Modify: `server/app/src/main/res/values-es/strings.xml`
- Modify: `app/FUP_en_US.ts`
- Modify: `app/fup_es.ts`
- Modify: `docs/design_notifications_calls.md`
- Modify: `docs/api-contract.md`

- [ ] **Step 1: Add and translate strings**

Use strings for:
- Automatically copy OTP codes
- OTP auto-copy
- Use global
- On
- Off
- Copy
- Copied
- Could not copy

- [ ] **Step 2: Update contract documentation**

Document optional v2 `otpContext` in `/notification`, capped at 8 KiB, and state that it is used only locally for OTP detection.

- [ ] **Step 3: Run localization/build checks**

Compile Android resources and Qt translation catalogs.

Expected: no missing Spanish or English resources; desktop build passes.

### Task 9: Final verification

**Files:**
- Modify: `.swarm/plan_opencode_otp_copy_preferences.md`
- Modify: plan file checkboxes

- [ ] **Step 1: Run focused detector tests**

Run `otp_detector_test` and confirm broad cases pass.

- [ ] **Step 2: Run Android tests/build**

Run:

```bash
cd /Users/san/Projects/FUP/server
./gradlew testDebugUnitTest
./gradlew assembleDebug
```

- [ ] **Step 3: Build desktop**

Run a clean shadow Qt build and, if tooling is available, macOS bundle smoke check.

- [ ] **Step 4: Review diff/privacy**

Confirm no OTP value is written to logs, settings, analytics, or caches. Confirm global/per-device precedence and stale/deduplication behavior.

- [ ] **Step 5: Mark plan complete**

Update `.swarm/plan_opencode_otp_copy_preferences.md` and this plan as complete only after verification evidence exists.
