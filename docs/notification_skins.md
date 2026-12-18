# Notification popup skins and sound

The popup card (`NotificationCard`, shown when Settings > "Notification style" is "Popup with buttons") has
several looks. Each one copies what a system shows natively and follows the light or dark palette of the
desktop. Settings > "Popup appearance" picks one, "Preview" shows a sample card, and the choice is saved as
`ui/notificationSkin`.

| Id | Setting name | Imitates | Layout | Where "automatic" puts it |
| --- | --- | --- | --- | --- |
| `auto` | Automatic (this system) | the skin of the system FUP runs on | | |
| `own` | FUP | the FUP look: clear hierarchy, accent on the reply button | icon at the left | system default |
| `mac` | macOS | Notification Center banner (vibrancy material, system shadow, equal buttons, close on hover) | icon at the left | top right |
| `windows` | Windows | Windows 11 toast (header with the app, full-width buttons, accent button) | header on top | bottom right |
| `linux` | Linux (GNOME) | GNOME Shell banner (pill buttons, close on hover) | icon at the left | top center |
| `kde` | Linux (KDE Plasma) | Plasma popup (app line above the title, bordered buttons) | icon at the left | bottom right |
| `android` | Android | Material 3 heads-up of the phone (flat accent buttons) | header on top | top center |

"Popup position" still overrides the corner; "Top center" is new. Samples of every skin, light and dark, are in
`dist/previews/notification_skins.png`.

## What a card shows

- **App icon**: the launcher icon of the phone app. The icon the phone sends with a notification is its small
  status-bar icon (a white silhouette), which is unreadable on a card, so it is only a fallback.
- **Title**: what the phone puts in the title (the sender or the conversation). Without one, the app name.
- **App line**: `<app> · <device>`; the device name only when several phones are known.
- **Time**: "now", "N min" or the clock time; refreshed every 30 s (skins that show it).
- **Buttons**: the local "Copy" button for a detected code, then the phone actions (up to three, the rest in "...").
  Equal parts of the row in stretching skins, natural widths otherwise. The reply action (or the only action) uses
  the accent fill in skins with `primaryAccent`.

## Adding a skin

A skin is plain data in `app/notification_skin.cpp`: one `Skin` entry in `build()` (size, radius, padding, type
sizes, layout `IconLeft` or `HeaderTop`, switches such as `buttonsStretch`, `closeOnHover`, `material`, the default
corner) and a color function that gives `Colors` for light and dark. The card, the stack placement and the
settings list read the registry, so nothing else changes. Strings for the name go through
`QT_TR_NOOP` (context `NotificationSkin`).

Placement: a card with a shadow has transparent pixels around its visible edge (`Skin::shadow`, exposed as
`NotificationCard::visualInset()`); `NotificationStack::relayout()` subtracts them so every skin sits on the same
margin. The macOS skin has no painted shadow: the window gets the system shadow and an `NSVisualEffectView`
(`MacMaterial`) behind the card; every other skin draws a soft blurred shadow once per size and turns the system
shadow off, otherwise macOS draws a hard ring around it.

## Checking a skin

- `FUP_SKIN_PREVIEW=<id> FUP.app/Contents/MacOS/FUP` shows the sample card of that skin a few seconds after start.
- `FUP_SKIN_SNAPSHOT_DIR=<absolute dir> FUP.app/Contents/MacOS/FUP` writes a PNG of every skin, light and dark,
  with a chat message, a one-time code and a plain notification, then exits.

## Sound

- **Popup cards**: the system notification sound plays when a new card appears and when a card is updated with new
  text (`popup_style::playNotificationSound()`, at most once every 700 ms). macOS plays the user's alert sound
  (`NSBeep`), Windows the default beep of the sound scheme (`MessageBeep`), Linux `canberra-gtk-play`
  (`message-new-instant`), then `paplay`, then a beep. Silent Android notifications never make a sound.
- **System notifications (macOS)**: FUP and the notifier apps ask for the Sound permission too and set
  `UNNotificationSound.defaultSound` on every non-silent notification.
- **Setting**: Settings > "Play a sound with notifications" (`ui/notificationSound`, on by default) covers both.
- **Permission**: macOS keeps the Sound switch per app. Notifier apps were first authorized without it, so the first
  run of this version resets them once (`notifier/soundAuth`, `notifier/generation`; see `docs/mac_notifier.md`);
  macOS then asks again, once per phone app. The Settings permission label says when FUP itself is allowed but its
  sound is off in macOS settings.
