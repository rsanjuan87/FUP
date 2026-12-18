#ifndef POPUP_STYLE_H
#define POPUP_STYLE_H

#include <QColor>
#include <QPalette>
#include <QPixmap>
#include <QSize>
#include <QString>

/// Shared look of the notification and call popups. Colors come from the QPalette; the only
/// fixed colors are the call button fills (see semantic()).
namespace popup_style {

enum class Role { Answer, Reject, HangUp };
enum class Corner { TopRight, BottomRight, TopLeft, BottomLeft, TopCenter };
enum class Glyph { Close, More, Send, Answer, Reject, HangUp, Listen, Phone, Alert, Check, Link };

constexpr int kCardWidth = 360;
constexpr int kCardRadius = 10;
constexpr int kCardPadding = 12;
constexpr int kCardMinHeight = 64;
constexpr int kIconSize = 40;
constexpr int kButtonHeight = 28;
constexpr int kCallButtonHeight = 36;
constexpr int kCallButtonWidth = 150;
constexpr int kMargin = 12;
constexpr int kGap = 8;
constexpr int kMaxVisibleCards = 4;
constexpr int kMaxQueuedCards = 20;

bool isDark(const QPalette &palette);
QColor cardFill(const QPalette &palette);
QColor cardBorder(const QPalette &palette);
QColor secondaryText(const QPalette &palette);

/// Fill of the call buttons: green for Answer, red for Reject and Hang up (white text).
QColor semantic(Role role);

/// Single-color glyph drawn with QPainter, tinted with `color` (works in dark mode).
QPixmap glyph(Glyph kind, const QColor &color, int size, qreal devicePixelRatio);

/// Image cut to a rounded square.
QPixmap roundedPixmap(const QPixmap &source, int size, int radius, qreal devicePixelRatio);

/// Round avatar with the first letter of `name`, or a phone glyph when the name is empty.
QPixmap avatar(const QString &name, const QPalette &palette, int size, qreal devicePixelRatio);

/// `setting` is "auto", "on" or "off". Auto reads the system accessibility option.
bool reducedMotion(const QString &setting);

/// `setting` is "auto", "topRight", "bottomRight", "topLeft", "bottomLeft" or "topCenter".
/// "auto" (or anything else) gives `automatic`, which the notification skin provides.
Corner corner(const QString &setting, Corner automatic);

/// Plays the system notification sound (the user's alert sound on macOS, the notification sound
/// of the theme on Windows and Linux). Never more than once every 700 ms. Does nothing when
/// the platform has no way to play it.
void playNotificationSound();

/// Windows only: true while the OS says notifications should not interrupt (full screen,
/// presentation mode, busy). Always false elsewhere.
bool systemIsBusy();

/// Removes control characters (keeps '\n') and cuts to `maxLength` characters.
QString sanitizePlain(const QString &text, int maxLength);

} // namespace popup_style

#ifdef Q_OS_MAC
bool popupStyleMacReducedMotion();
void popupStyleMacPlaySound();
#endif

#endif // POPUP_STYLE_H
