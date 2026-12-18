# Notifier apps (macOS): the icon of the phone app on each banner

macOS always draws the icon of the process that posts a notification. FUP posts everything itself, so
every banner carried the FUP icon. To show the icon (and name) of the Android app that raised the
notification, FUP posts it through a tiny helper that lives in a bundle wearing that app's icon.

## Pieces

| Piece | File | Job |
| --- | --- | --- |
| Helper | `app/mac_notifier/fup_notifier.m` | Objective-C executable, no Qt, no ports. Posts, removes and reports clicks. Built by `FUP.pro` into `FUP.app/Contents/Resources/fup_notifier`. |
| Bundle manager | `app/mac_notifier_apps.{h,cpp}` | Creates one `.app` per (phone, phone app) on first use, off the UI thread, and talks to it through files. |
| Router | `app/mac_notifications.{h,mm}` | `post(..., origin)` goes through a notifier app when there is an icon; otherwise (or if the bundle cannot be built) FUP posts it itself, as before. |
| Icon | `app/mac_icns.{h,cpp}` | PNG to icns (shared with the launcher writer). |

## Flow

1. `MainWindow::deliverNative` passes the origin (device, package, label, icon file of the phone app).
2. First time for that app: the bundle is created in `<cache>/org.santech.fup/notifier/apps/<hash of device>/<package>.app`
   (the icon as `icon.icns`, the helper as `Contents/MacOS/notifier`, ad hoc signature, bundle id
   `org.santech.fup.notifier.<hash>.<package>`). It is rebuilt when the icon, the name, the helper or the FUP
   path change (`fup_notifier.stamp`). While it is being built the notification waits in a queue.
3. FUP writes `{"op":"post"|"remove", ...}` into `notifier/spool/<bundle id>/` and runs `open -g -a <bundle>`.
   The helper rescans the spool while it runs and exits about 1.5 s after the last request.
4. Click, button, reply or dismissal: macOS starts the helper again, which writes `{"kind":"tap"|"act"|"dismiss",...}`
   into `notifier/inbox/` and runs the FUP executable with `fup://notify`.
5. FUP (`Application::notifierResponses` -> `MainWindow::drainNotifierInbox`) reads the inbox. A `tap` opens the
   phone app that raised the notification in its scrcpy window and then fires the notification's own tap action
   (`notification_open`, see `docs/architecture.md`) on that window's virtual display. The same happens when a popup
   card, the direct macOS banner or a tray message is clicked.

## Single instance

The helper is not FUP and opens no port. The only thing it starts is the FUP executable with
`fup://notify`: that is a second launch for `QSingleApp`, which forwards the message to the running FUP and exits
before binding anything. A dismissal never starts FUP; it is only reported to a FUP that is already running.

## Permissions

Each notifier app is a separate app for macOS: the first notification of every phone app asks once
("Notifications of Waze..."). The answer is kept per app and can be changed in System Settings >
Notifications, where each phone app appears by name and icon. If the user denies one, that app's notifications
are dropped (FUP does not override the choice).

## Recovering a lost permission

macOS asks only once per app and never again after a refusal, so there are two ways back (Settings >
Devices > notifications, macOS only):

- FUP itself: the section shows the state (allowed, not asked yet, turned off). "Ask for permission" shows the
  macOS prompt while it was not asked yet; once refused, "Open macOS Notification Settings..." is the only way,
  and the state refreshes when the dialog is activated again.
- Phone apps: the helper reports a refusal (`{"kind":"denied"}` in the inbox, once per app and run) and FUP shows a
  tray message that opens that app's entry in System Settings (macOS 13+). "Reset phone app permissions..." deletes
  every notifier app and raises the generation saved in `notifier/generation`; the generation is part of the bundle id
  (`...<package>.g<N>`), so macOS sees new apps and asks again at the next notification of each phone app.

## Sound

Notifier apps and FUP request the Alert and Sound permissions and set the default notification sound on every
non-silent notification (the `sound` field of a `post` request). Apps authorized before the sound existed only had
Alert, and macOS asks again only for a new app, so the first start of this version raises the notifier generation
once (`notifier/soundAuth`), which recreates every notifier app under a new id.

## Limits

- Notifications of a package with no cached icon (for example `com.android.shell`) keep the FUP icon.
- Responses older than 10 minutes are ignored, so an old click never opens an app later.
- Stale notifier apps are not removed automatically yet.
