#ifndef WINDOWS_EFFECTS_H
#define WINDOWS_EFFECTS_H

#include <QColor>
#include <functional>

class QApplication;
class QWidget;

/// Windows-only look and feel: dark mode that follows the system, dark title bars, rounded corners,
/// Mica / Acrylic backdrops and the system accent color. Every DWM and NT call is resolved at run
/// time (QLibrary), so the application still starts on Windows 7/8/10 where an entry point or an
/// attribute does not exist; a missing feature simply reports false. On every other platform each
/// function is a no-op that returns the "not available" value.
namespace windows_effects {

enum class Backdrop { None, Mica, Acrylic, MicaAlt };

/// Windows build number (RtlGetVersion), 0 when unknown or not on Windows. 22000 is Windows 11,
/// 22621 (22H2) is the first build with DWMWA_SYSTEMBACKDROP_TYPE.
int buildNumber();
/// "Choose your default app mode" is dark (registry AppsUseLightTheme == 0).
bool isSystemDark();
/// Windows high contrast theme is on: the app must not restyle anything.
bool highContrast();
/// Accent color from the DWM registry key; invalid color when it cannot be read.
QColor accentColor();
/// "Transparency effects" switch of Personalization > Colors.
bool transparencyEnabled();

/// Installs the app-wide behavior: dark Fusion palette while the system is dark (the native Qt 5
/// style cannot draw dark), the original native style and palette in light mode, dark title bar
/// and rounded corners on every top-level window as it is shown, and live reaction to system
/// theme/accent changes. `onSystemChange` runs after each system change (so the caller repaints).
void install(QApplication &app, std::function<void()> onSystemChange);

/// Window level helpers; each returns true only when Windows accepted the setting.
bool setDarkTitleBar(QWidget *window, bool dark);
bool setRoundedCorners(QWidget *window, bool rounded);
/// Needs build >= 22621 and "Transparency effects" on; returns false (keep the solid background)
/// otherwise. The window must paint its client area transparent where the backdrop should show.
bool setBackdrop(QWidget *window, Backdrop backdrop);

} // namespace windows_effects

#endif // WINDOWS_EFFECTS_H
