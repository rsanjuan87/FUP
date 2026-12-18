#ifndef NOTIFICATION_SKIN_H
#define NOTIFICATION_SKIN_H

#include <QColor>
#include <QList>
#include <QPalette>
#include <QString>

#include "popup_style.h"

/// Looks of the popup notification card. Every skin is plain data (metrics, a layout kind and a
/// color function), so a new look is one entry in notification_skin.cpp: the card, the placement
/// and the settings list pick it up by itself.
///
/// The skins imitate what each system shows natively (macOS banner, Windows 11 toast, GNOME banner,
/// KDE Plasma popup, Android heads-up) and follow the light / dark palette of the desktop.
namespace notification_skin {

enum class Layout {
    IconLeft,   ///< App icon at the left, text column at the right (macOS, GNOME, KDE, own).
    HeaderTop   ///< Small app icon and name in a header row, content below (Windows, Android).
};

/// Colors of one skin in one palette (light or dark).
struct Colors {
    QColor fill;           ///< Card surface (translucent when the material is not available).
    QColor border;
    QColor title;
    QColor text;
    QColor secondary;      ///< App name, time, subtitle.
    QColor buttonFill;
    QColor buttonHover;
    QColor buttonPressed;
    QColor buttonText;
    QColor buttonBorder;   ///< Transparent: no border.
    QColor primaryFill;    ///< Accent button (the reply action or the first action).
    QColor primaryHover;
    QColor primaryText;
    QColor closeHover;
    QColor inputFill;
    QColor inputBorder;
};

struct Skin {
    QString id;                    ///< Stored in the settings ("ui/notificationSkin").
    const char *name = nullptr;    ///< English display name; translated with context "NotificationSkin".
    Layout layout = Layout::IconLeft;

    // Geometry, in logical pixels.
    int width = 380;               ///< Visible card width (the shadow margin is added around it).
    int radius = 12;
    int padding = 14;
    int spacing = 8;               ///< Between rows.
    int shadow = 12;               ///< Transparent margin that holds the painted shadow; 0 = none.
    int iconSize = 40;
    int iconRadius = 10;           ///< Corner radius of the app icon; -1 draws a circle.
    int buttonHeight = 30;
    int buttonRadius = 8;

    // Type, in pixels.
    int titlePx = 14;
    int textPx = 13;
    int smallPx = 11;
    int buttonPx = 13;
    bool titleBold = true;

    // Content.
    bool showSubtitle = true;      ///< "<app> · <device>" line under the title (IconLeft).
    bool showAppHeader = true;     ///< Header row with the app name (HeaderTop).
    bool showTime = true;          ///< Relative time of the notification.
    bool buttonsStretch = false;   ///< Buttons share the row in equal parts.
    bool buttonsFlat = false;      ///< Text buttons without a fill (accent colored).
    bool primaryAccent = false;    ///< The reply (or first) action uses the accent fill.
    bool closeOnHover = false;     ///< The close button only shows while the pointer is over the card.
    bool material = false;         ///< macOS: vibrancy behind the card and the system shadow.

    popup_style::Corner corner = popup_style::Corner::TopRight;   ///< Where "automatic" puts the stack.

    Colors (*colors)(const QPalette &palette, bool dark) = nullptr;
    Colors resolve(const QPalette &palette) const;
};

/// Every skin, in the order the settings list shows them. Always at least "own".
const QList<Skin> &all();
/// The skin with that id; an unknown id gives "own".
const Skin &byId(const QString &id);
/// "mac", "windows" or "linux": the skin that matches the system FUP runs on.
QString hostId();
/// "auto" (or anything unknown) becomes hostId(); a known id stays.
QString resolveId(const QString &setting);
/// The skin to draw for a settings value ("auto", "mac", ...).
const Skin &forSetting(const QString &setting);

} // namespace notification_skin

#endif // NOTIFICATION_SKIN_H
