#ifndef LAUNCHPAD_SETTINGS_H
#define LAUNCHPAD_SETTINGS_H

#include <QPoint>
#include <QString>
#include <QStringList>

/// Presentation style of the per-device launchpad ("Inicio").
enum class LaunchpadStyle {
    Grid,    ///< large icon grid centered on the screen, like macOS Launchpad
    Start,   ///< compact popup: pinned tiles plus an A-Z list, like the Windows Start menu
    List,    ///< narrow classic menu: favorites, recents, everything else
    Search   ///< a search box with a short result list, like Spotlight
};

namespace launchpad {
/// Stable id used in the settings file: "grid", "start", "list" or "search".
QString styleId(LaunchpadStyle style);
/// Unknown ids give the default style of the platform.
LaunchpadStyle styleFromId(const QString &id);
/// Grid on macOS, Start on Windows, List elsewhere.
LaunchpadStyle defaultStyle();
/// Plain-text package id check used for pinned and recent ids read from the file.
bool isValidPackageId(const QString &pkgId);

constexpr int kMinIconSize = 32;
constexpr int kMaxIconSize = 128;
constexpr int kDefaultIconSize = 96;
constexpr int kMaxRecents = 12;
constexpr int kMaxPinned = 60;
} // namespace launchpad

/// Per-device launchpad settings, stored in the `[launchpad]` group of the FUP settings
/// file (the same file Config uses). The device id is percent-encoded, so a serial coming
/// from outside cannot add key levels. Every setter only changes memory; call save().
class LaunchpadSettings
{
public:
    explicit LaunchpadSettings(const QString &deviceId);

    /// Same path Config uses: $HOME/.config/org.santech.FUP.
    static QString settingsFilePath();

    void load();
    /// Writes this device only; other devices and other groups are left as they are.
    void save() const;

    QString deviceId() const { return m_deviceId; }

    LaunchpadStyle style = launchpad::defaultStyle();
    int iconSize = launchpad::kDefaultIconSize;
    bool showLabels = true;
    /// "alpha" or "recent".
    QString sort = QStringLiteral("alpha");
    /// Package ids in the order the user wants them.
    QStringList pinned;
    /// Newest first, at most launchpad::kMaxRecents.
    QStringList recents;
    bool closeOnOpen = true;
    bool hasLastPosition = false;
    QPoint lastPosition;

    bool isPinned(const QString &pkgId) const { return pinned.contains(pkgId); }
    /// Returns true when the list changed.
    bool setPinnedFlag(const QString &pkgId, bool pin);
    /// Moves the package to the front of the recents, trims the list.
    void noteOpened(const QString &pkgId);
    /// Brings every value back into its valid range.
    void normalize();

private:
    QString m_deviceId;
};

#endif // LAUNCHPAD_SETTINGS_H
