# Android First-Run Onboarding Design

## Goal

The first launch of the Android companion is a guided, one-page-at-a-time setup flow. After setup is completed, the normal app is a compact status screen instead of a long checklist.

## Onboarding

The flow is:

1. Welcome
2. Notification access
3. Show notifications
4. Phone call permissions
5. Battery optimization
6. USB debugging
7. Xiaomi, Redmi, or POCO settings, when applicable
8. Done

Each page shows a progress indicator, page title, explanation, live permission state, and primary action.

Notification access and USB debugging are required and do not offer Skip. POST_NOTIFICATIONS, calls, battery, and Xiaomi are skippable.

Runtime permissions use Android dialogs. Notification access, battery, USB, and vendor settings open system screens. Returning to FUP refreshes live state. Permanently denied runtime permissions open app info.

## Persistence

SharedPreferences stores:

- `onboarding_completed`: whether the user completed or skipped to the end of onboarding.
- `onboarding_page`: the current page index.

Reopening setup from the main screen resets the page to Welcome. Revoking permissions later does not automatically relaunch onboarding; the main screen shows only missing or denied items.

## Main Screen

The normal screen contains:

- Connection status and check-connection action.
- A Permissions to review card containing only missing or denied applicable items.
- About and settings, including Review setup.

Granted permissions are hidden from the normal screen.

## Visual System

- Jetpack Compose with Material3.
- Edge-to-edge layout.
- Existing FUP brand mark and status colors.
- Rounded cards, clear required/optional labels, minimum 48 dp actions.
- One centered content column with a 640 dp maximum width.
- No second setup checklist in the normal main screen.
