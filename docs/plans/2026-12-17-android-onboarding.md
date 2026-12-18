# Android First-Run Onboarding Implementation Plan

> **For agentic workers:** Use `mobiai-mobile-executing-plans-with-subagents` (recommended) or `mobiai-mobile-executing-plans` to implement this plan task-by-task. Steps use checkbox syntax for tracking.

**Goal:** Replace the Android setup checklist with a polished first-run onboarding wizard, then show only connection, missing permissions, and About in the main screen.

**Architecture:** Keep the existing `SetupSnapshot`, `SetupId`, `SetupChecker`, and system-screen launcher architecture. Add an onboarding state machine and persisted completion flag in `MainActivity`; render either `OnboardingScreen` or `MainScreen` from Compose. Store only UI preferences in SharedPreferences.

**Tech Stack:** Kotlin, Jetpack Compose, Material3, SharedPreferences, Android Activity Result APIs

**Platform:** Android

---

## Scope

- First launch shows one onboarding page at a time.
- The listener and USB pages are required; other pages are skippable.
- Runtime and system permissions refresh through `onResume()` and permission callbacks.
- Permanently denied runtime permissions open app info.
- The normal main screen hides granted setup items and completed setup progress.
- No test files unless the user explicitly requests them.

### Task 1: Persist onboarding completion

**Files:**
- Modify: `server/app/src/main/java/org/santech/fup/MainActivity.kt`
- Modify: `server/app/src/main/java/org/santech/fup/ui/SetupModel.kt`

- [ ] **Step 1: Add onboarding preferences to `MainActivity`**

Add constants:

```kotlin
private const val KEY_ONBOARDING_COMPLETED = "onboarding_completed"
private const val KEY_ONBOARDING_PAGE = "onboarding_page"
```

Add state:

```kotlin
private var onboardingCompleted by mutableStateOf(uiPrefs.getBoolean(KEY_ONBOARDING_COMPLETED, false))
private var onboardingPageIndex by mutableStateOf(uiPrefs.getInt(KEY_ONBOARDING_PAGE, 0).coerceAtLeast(0))
```

- [ ] **Step 2: Persist onboarding progress and completion**

```kotlin
private fun saveOnboardingPage(index: Int) {
    onboardingPageIndex = index
    uiPrefs.edit().putInt(KEY_ONBOARDING_PAGE, index).apply()
}

private fun completeOnboarding() {
    onboardingCompleted = true
    uiPrefs.edit()
        .putBoolean(KEY_ONBOARDING_COMPLETED, true)
        .putInt(KEY_ONBOARDING_PAGE, 0)
        .apply()
}

private fun reopenOnboarding() {
    onboardingCompleted = false
    saveOnboardingPage(0)
}
```

### Task 2: Add onboarding UI actions

**Files:**
- Modify: `server/app/src/main/java/org/santech/fup/MainActivity.kt`
- Modify: `server/app/src/main/java/org/santech/fup/ui/HomeScreen.kt`

- [ ] **Step 1: Add actions for onboarding navigation**

Add to `HomeActions`:

```kotlin
val onOnboardingBack: () -> Unit,
val onOnboardingNext: () -> Unit,
val onOnboardingSkip: () -> Unit,
val onReopenOnboarding: () -> Unit,
val onOnboardingComplete: () -> Unit,
```

- [ ] **Step 2: Implement navigation in `MainActivity`**

```kotlin
private fun onboardingNext() {
    val pages = snapshot.pages
    val next = (onboardingPageIndex + 1).coerceAtMost(pages.lastIndex)
    saveOnboardingPage(next)
}

private fun onboardingBack() {
    saveOnboardingPage((onboardingPageIndex - 1).coerceAtLeast(0))
}

private fun onboardingSkip() {
    val page = snapshot.pages.getOrNull(onboardingPageIndex)
    if (page != null && page.skippable) onboardingNext()
}
```

Required pages do not expose a Skip button. The Done page calls `completeOnboarding()` and opens the main screen.

### Task 3: Build the onboarding Compose screen

**Files:**
- Modify: `server/app/src/main/java/org/santech/fup/ui/HomeScreen.kt`
- Modify: `server/app/src/main/res/values/strings.xml`

- [ ] **Step 1: Add English onboarding strings**

Add strings for welcome, next, back, skip, continue, finish, page labels, and Done details.

```xml
<string name="onboarding_welcome_title">Welcome to FUP</string>
<string name="onboarding_welcome_detail">Set up the few permissions FUP needs to mirror notifications and calls to your computer.</string>
<string name="onboarding_next">Continue</string>
<string name="onboarding_back">Back</string>
<string name="onboarding_skip">Skip for now</string>
<string name="onboarding_finish">Open FUP</string>
<string name="onboarding_done_title">Everything is ready</string>
<string name="onboarding_done_detail">FUP can now sync with your computer. You can review or change permissions later.</string>
```

- [ ] **Step 2: Add `OnboardingScreen`**

Render a full-screen centered card for one `OnboardingPage` at a time:

- Top: progress indicator and page count.
- Middle: icon, title, explanation, status.
- Bottom: Back, Skip when allowed, primary action.
- Show each page item as a compact status row and perform one native action or permission request.
- Welcome and Done use informational layouts.
- Required pages have no Skip button.
- Xiaomi is informational and skippable.

Use the existing `StepSpec` mapping as the source for titles, descriptions, icons, and action labels. Do not duplicate permission data outside `SetupModel`.

### Task 4: Split onboarding and main Compose roots

**Files:**
- Modify: `server/app/src/main/java/org/santech/fup/ui/HomeScreen.kt`
- Modify: `server/app/src/main/java/org/santech/fup/MainActivity.kt`

- [ ] **Step 1: Replace the existing `HomeScreen` content root**

Render `OnboardingScreen` when `onboardingCompleted == false`; otherwise render `MainScreen`.

```kotlin
if (onboardingCompleted) {
    MainScreen(...)
} else {
    OnboardingScreen(...)
}
```

- [ ] **Step 2: Keep the existing top bar and brand treatment**

Both screens use `FUPTheme` and existing `BrandMark`. The onboarding screen is edge-to-edge and uses no setup checklist.

### Task 5: Reduce the normal main screen

**Files:**
- Modify: `server/app/src/main/java/org/santech/fup/ui/HomeScreen.kt`

- [ ] **Step 1: Remove setup progress and granted permissions from the main UI**

Replace `checklistSection()` with `attentionSection(snapshot, actions)`:

- Show `StatusCard(snapshot, actions)`.
- Show only ungranted applicable `SetupId` items.
- Hide granted items, including granted optional permissions.
- Show no progress bar and no checklist heading.
- Show an About section at the bottom.

- [ ] **Step 2: Add a compact denied-permission card**

For each missing item:

- Permanently denied runtime permission: “Open app info”.
- Notification access: open listener settings or app info.
- Battery: open system battery settings.
- USB: developer options or About phone.
- Skippable calls: compact optional call-permissions card.

- [ ] **Step 3: Add a setup review entry**

Keep About and add “Review setup” to reopen onboarding:

```kotlin
OutlinedButton(onClick = actions.onReopenOnboarding) {
    Text("Review setup")
}
```

No granted setup item is shown in this review entry.

### Task 6: Refresh state when returning from system screens

**Files:**
- Modify: `server/app/src/main/java/org/santech/fup/MainActivity.kt`

- [ ] **Step 1: Refresh snapshot and advance completed pages**

In `onResume()`:

```kotlin
CallMonitor.refresh(this)
Handshake.request(this)
refresh()
advanceCompletedOnboardingPages()
```

When the current onboarding page becomes complete, keep it visible until the user presses Continue. Do not auto-advance because the user should see confirmation.

- [ ] **Step 2: Keep main attention state current**

`refresh()` rebuilds `SetupSnapshot` and derives an attention list from ungranted, previously relevant, or currently missing setup items.

### Task 7: Add the design document

**Files:**
- Create: `docs/designs/2026-12-17-android-onboarding-design.md`

- [ ] **Step 1: Save the approved design**

Include the page order, required/optional rules, persistence behavior, and main-screen sections.

### Task 8: Build and manual verify

**Files:**
- No test files.

- [ ] **Step 1: Build the Android debug APK**

Run:

```bash
cd server
./gradlew assembleDebug
```

Expected: `BUILD SUCCESSFUL`.

- [ ] **Step 2: Install on emulator**

```bash
adb -s emulator-5554 install -r app/build/outputs/apk/debug/app-debug.apk
```

- [ ] **Step 3: Verify first launch**

Clear app data first:

```bash
adb -s emulator-5554 shell pm clear org.santech.fup
adb -s emulator-5554 shell am start -n org.santech.fup/.MainActivity
```

Verify:

- Welcome is the first screen.
- Listener and USB pages cannot be skipped.
- Optional pages show Skip.
- Granting or denying permissions updates the current page.
- Done transitions to the main screen.
- App restart stays on the main screen.
- Revoked permissions appear only in the missing-permission section.
- Granted permissions do not appear in the main screen.

### Task 9: Final verification

- [ ] **Step 1: Rebuild and check git diff**

```bash
cd server
./gradlew assembleDebug
git diff --check
```

- [ ] **Step 2: Package and relaunch desktop if Android changes affect notification mirroring**

This task only adds UI unless setup behavior changes. No desktop packaging is required unless implementation reveals an Android contract change.
