#ifndef NATIVE_LAUNCHER_WRITER_H
#define NATIVE_LAUNCHER_WRITER_H

#include <QHash>
#include <QImage>
#include <QList>
#include <QString>
#include <memory>

// One phone app to expose as a native OS launcher.
struct NativeLauncherSpec {
    QString pkgId;     // validated Android package id
    QString label;     // label as reported by the phone (untrusted text)
    QString iconPath;  // local PNG written by AppAdder (may be missing)
    // Human name of the device the launcher belongs to (macOS: folder "Apps de FUP/<name>").
    // Optional: empty falls back to the name given to setDeviceName(), then to the device id.
    QString deviceName;
};

// Result of a create/remove run, used for the tray message.
struct NativeLauncherResult {
    int succeeded = 0;
    int failed = 0;
    QString errorText;
};

// Writes (and removes) OS-native launchers that open "fup://launch?device=..&pkg=.."
// so a phone app can be started from Launchpad/Spotlight/Start menu/app grid.
// Implementations are chosen at compile time by NativeLauncherWriter::create().
class NativeLauncherWriter
{
public:
    virtual ~NativeLauncherWriter() = default;

    // False on platforms whose writer is still a stub.
    virtual bool isSupported() const = 0;

    virtual NativeLauncherResult createLaunchers(const QString &deviceId,
                                                 const QList<NativeLauncherSpec> &apps) = 0;
    // Removes only launchers that FUP created for this device.
    virtual NativeLauncherResult removeLaunchers(const QString &deviceId) = 0;

    // Per-app operations. createLauncher replaces this app's own launcher when it exists.
    // removeLauncher succeeds with succeeded == 0 and failed == 0 when there was none.
    // hasLauncher is true only for a launcher FUP created for this device and package.
    virtual NativeLauncherResult createLauncher(const QString &deviceId,
                                                const NativeLauncherSpec &spec) = 0;
    virtual NativeLauncherResult removeLauncher(const QString &deviceId, const QString &pkgId) = 0;
    virtual bool hasLauncher(const QString &deviceId, const QString &pkgId) const = 0;

    // ---- Device names, per-device Home launcher, migration ---------------------------------
    // These have default implementations (unsupported / no-op) so a platform writer only
    // overrides what it can do.

    // Remembers the display name used by later create calls that carry no deviceName.
    void setDeviceName(const QString &deviceId, const QString &name);

    // Renames the device's launcher folder (macOS) and its Home launcher after a device rename.
    // Succeeds with succeeded == 0 when FUP has nothing for this device.
    virtual NativeLauncherResult renameDevice(const QString &deviceId, const QString &newName);
    // Moves launchers created by earlier FUP versions into the current layout (only bundles
    // carrying the FUP marker for this device). succeeded = number moved.
    virtual NativeLauncherResult migrateLegacyLaunchers(const QString &deviceId,
                                                        const QString &deviceName);

    // Per-device Home launcher: named "Apps of/de <device name>", icon = device icon, opens
    // homeUrl(deviceId). removeLaunchers() leaves it alone; removeHomeLauncher() removes it.
    // iconPath is a PNG (squared with the same rule as app icons); empty = default icon.
    virtual NativeLauncherResult createHomeLauncher(const QString &deviceId,
                                                    const QString &deviceName,
                                                    const QString &iconPath);
    virtual NativeLauncherResult removeHomeLauncher(const QString &deviceId);
    virtual bool hasHomeLauncher(const QString &deviceId) const;

    // Finder folder icons (macOS): the root "Apps de FUP" folder gets the FUP glyph and the
    // device folder gets `deviceIcon` (square image). Folders that do not exist are skipped.
    // No-op elsewhere.
    virtual void updateFolderIcons(const QString &deviceId, const QImage &deviceIcon);

    static std::unique_ptr<NativeLauncherWriter> create();

    // Shared helper: "fup://home?device=<enc>" (device id percent-encoded).
    static QString homeUrl(const QString &deviceId);
    // Pkg id stored in markers for the Home launcher; never a valid package id.
    static QString homeMarkerPkg();
    // Shared helper: copy of the image padded to a centered transparent square (no scaling,
    // no cropping). Null image in, null image out. Used before every icon conversion.
    static QImage squaredIcon(const QImage &src);

    // Shared helper: "fup://launch?device=<enc>&pkg=<enc>" with every value percent-encoded.
    static QString launchUrl(const QString &deviceId, const QString &pkgId);
    // Shared helper: safe file name from untrusted text (no '/', ':', control chars, leading '.').
    static QString sanitizeFileName(const QString &label);

protected:
    // spec name > registered name > device id.
    QString resolveDeviceName(const QString &deviceId, const QString &specName) const;

private:
    QHash<QString, QString> m_deviceNames;
};

#endif // NATIVE_LAUNCHER_WRITER_H
