#ifndef FILE_INTEGRATION_H
#define FILE_INTEGRATION_H

#include <QString>

/// "Install on Android with FUP" in the right-click menu of .apk and .aab files.
///
/// Every entry runs the current FUP executable with the selected files as arguments; a running FUP
/// receives them (single-instance) and installs them (MainWindow::installFiles).
///
///   macOS    Quick Action ~/Library/Services/Install on Android with FUP.workflow (Finder >
///            right-click > Quick Actions). The app also declares .apk / .aab as document types,
///            so "Open With > FUP" works too (info_mac.plist).
///   Windows  shell verb FUPInstall under HKCU\Software\Classes\SystemFileAssociations\.apk and
///            .aab (Windows 11: "Show more options")
///   Linux    "Open With" desktop entry + MIME type for .aab, KDE Plasma service menu, Nemo
///            action and a Nautilus script (GNOME Files > right-click > Scripts)
///
/// Nothing needs administrator rights: every entry lives in the user's own folders / registry hive.
class FileIntegration
{
public:
    static bool isSupported();
    /// True when the entry of this system exists.
    bool isInstalled() const;
    /// Creates (or rewrites, so the path is current) the entries, or removes them. False when some
    /// part could not be written.
    bool setInstalled(bool installed);

    /// State of the right-click entry as the system sees it. Only macOS can tell "disabled" (the user
    /// can switch a Quick Action off in System Settings > Extensions > Finder); elsewhere an installed
    /// entry is always enabled.
    enum class MenuState { Unsupported, NotInstalled, Enabled, Disabled };
    MenuState menuState() const;
    /// Asks the system for the entry again: writes it, switches it on if it was off and refreshes
    /// the system's list. True when the entry ends up installed and on.
    bool requestMenu();
    /// Opens the system page where the user can switch the entry on (macOS: Extensions; elsewhere
    /// nothing to open, returns false).
    static bool openMenuSettings();

    /// Title of the menu entry (not translated: it is stored in the system's own files).
    static QString menuTitle();

protected:
    QString appPath() const;
};

#endif // FILE_INTEGRATION_H
