#ifndef LINUX_THEME_H
#define LINUX_THEME_H

class QApplication;

/// Linux (and other X11/Wayland unix) theming. FUP never forces a style sheet or a style: Qt already
/// loads the desktop platform theme (GTK, KDE, ...) from XDG_CURRENT_DESKTOP, which supplies the
/// palette, the font and the icon theme. The only thing done here is a dark fallback for desktops
/// whose platform theme plugin is not installed (Qt then draws a light Fusion palette on a dark
/// desktop). Nothing here depends on a library that may be missing; on other platforms every
/// function is a no-op.
namespace linux_theme {

/// Applies the dark fallback when, and only when, the desktop asks for dark and Qt did not.
void install(QApplication &app);

/// The desktop prefers a dark appearance (GTK_THEME "...:dark", gsettings color-scheme or
/// gtk-theme, KDE color scheme name). False when it cannot be determined.
bool prefersDark();

} // namespace linux_theme

#endif // LINUX_THEME_H
