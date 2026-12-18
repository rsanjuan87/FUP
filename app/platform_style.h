#ifndef PLATFORM_STYLE_H
#define PLATFORM_STYLE_H

#include <QColor>
#include <QFont>
#include <QIcon>
#include <QPalette>
#include <QSize>
#include <QString>

class QApplication;
class QToolBar;

/// Small cross-platform seam between FUP and each desktop's native look. Windows and Linux get
/// their behavior from windows_effects.* and linux_theme.*; on macOS (owned by mac_effects.*)
/// every function here is a no-op or returns the value the app used before.
namespace platform_style {

/// Call once after QApplication exists. Windows: dark palette when the system is dark, dark title
/// bars, rounded corners; Linux: dark fallback when no platform theme supplies one. No-op on macOS.
void install(QApplication &app);

/// Font the FUP kit derives its type roles from. System font everywhere; on Windows 11 it is
/// "Segoe UI Variable Text" when installed (set FUP_NO_VARIABLE_FONT=1 to disable).
QFont systemFont();

/// System accent color, or an invalid color when the platform does not report one (the caller
/// then falls back to QPalette::Highlight). Always invalid on macOS (mac_effects answers there).
QColor accentColor();

/// Dark application palette (used where Qt cannot follow the system dark mode by itself).
QPalette darkPalette();

/// `source` redrawn as a single-color glyph (alpha mask tinted with `color`), at 1x, 2x and 3x.
QIcon monochromeIcon(const QIcon &source, const QColor &color, const QSize &logicalSize = QSize(24, 24));

/// Linux: the icon of the desktop theme called `themeName` when it exists, else the embedded
/// `fallbackResource` (for example ":/imgs/settings.png"). Other platforms: the resource.
QIcon themedIcon(const QString &themeName, const QString &fallbackResource);

/// Windows: flat, borderless standard toolbar (no bevel or gradient) that follows the palette.
/// Linux and macOS: untouched, so the desktop theme or the native style decides.
void polishToolBar(QToolBar *bar);

} // namespace platform_style

#endif // PLATFORM_STYLE_H
