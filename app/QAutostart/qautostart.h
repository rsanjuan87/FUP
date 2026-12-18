#ifndef AUTOSTART_H
#define AUTOSTART_H

#include <QString>

/// Starts the application when the user signs in, optionally hidden (tray only).
///
///   Windows  value "FUP" in HKCU\Software\Microsoft\Windows\CurrentVersion\Run
///   macOS    LaunchAgent ~/Library/LaunchAgents/org.santech.fup.autostart.plist
///   Linux    ~/.config/autostart/org.santech.FUP.desktop (XDG autostart: GNOME, KDE, Xfce...)
///
/// The entry runs the current executable (the AppImage itself when run from one). "Hidden" adds
/// the `--background` argument, which makes FUP start without opening its window.
class QAutostart
{
public:
    /// False on a platform without a way to start at login.
    static bool isSupported();
    /// The command line argument that starts the application hidden.
    static QString hiddenArgument();

    /// True when an autostart entry exists.
    bool isAutostart() const;
    /// True when that entry starts the application hidden.
    bool startsHidden() const;
    /// Creates (or rewrites, so the path is current) the entry, or removes it. Returns false when
    /// the system refused.
    bool setAutostart(bool autostart, bool hidden = false);

protected:
    QString appPath() const;
    QString entryName() const;
};

#endif // AUTOSTART_H
