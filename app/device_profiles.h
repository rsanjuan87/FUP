#ifndef DEVICE_PROFILES_H
#define DEVICE_PROFILES_H

#include <QDateTime>
#include <QImage>
#include <QObject>
#include <QPalette>
#include <QPixmap>
#include <QString>
#include <QStringList>

/// Per-device profile (name, icon) plus the registry of every device FUP has ever seen.
///
/// Stored in the FUP settings ini, group `[deviceProfiles]`, one key family per device. Device
/// serials come from outside, so they are percent-encoded before they become keys or file names.
/// Custom icons are copied (never linked) to `<AppDataLocation>/device_icons/<id>.png`.
///
/// The icon value is one of: empty (default icon, the phone preset), `preset:<phone|tablet|foldable>`
/// or the absolute path of a managed PNG.
class DeviceProfiles : public QObject
{
    Q_OBJECT
public:
    static constexpr qint64 kMaxImageBytes = 10 * 1024 * 1024;
    static constexpr int kMaxIconSize = 256;
    static constexpr int kMaxNameLength = 40;

    /// `settingsPath` and `dataDir` are only given by callers that need another location; empty
    /// means the same file Config uses and QStandardPaths::AppDataLocation.
    explicit DeviceProfiles(QObject *parent = nullptr, const QString &settingsPath = QString(),
                            const QString &dataDir = QString());

    /// Same file Config writes (`~/.config/org.santech.FUP`).
    static QString defaultSettingsPath();
    QString settingsPath() const { return _settingsPath; }

    /// Name chosen by the user, or `fallback` (the adb model/serial given by the caller), or the
    /// stored model hint, or the id. Never empty.
    QString displayName(const QString &id, const QString &fallback = QString()) const;
    /// Only the name the user typed (empty when never renamed).
    QString customName(const QString &id) const;
    /// Name read from the phone (`settings get global device_name`), empty when unknown.
    QString phoneName(const QString &id) const;
    /// Stores the name read from the phone; emits profileChanged() when it changes.
    void setPhoneName(const QString &id, const QString &name);
    /// Empty means the default icon. See the class comment for the other values.
    QString iconPath(const QString &id) const;

    /// Saves name and icon. `iconPath` may be empty, `preset:<name>`, the managed icon itself or
    /// any image file: an image is validated and copied. Returns false (and leaves the profile
    /// untouched) when the image is rejected; `error` then holds a short reason.
    bool setProfile(const QString &id, const QString &name, const QString &iconPath,
                    QString *error = nullptr);

    /// Registers a device that appeared. `lastConnection` is "usb", "tcp", "link" or empty (keeps the
    /// previous value). Emits knownDevicesChanged() only for a device never seen before.
    void noteSeen(const QString &id, const QString &modelHint, const QString &lastConnection = QString());

    /// Every id ever seen or given a profile, most recently seen first.
    QStringList knownDeviceIds() const;
    QDateTime firstSeen(const QString &id) const;
    QDateTime lastSeen(const QString &id) const;
    QString modelHint(const QString &id) const;
    QString lastConnection(const QString &id) const;
    /// Name of the virtual device behind an emulator ("Pixel_8_API_35"), kept so it can be started
    /// again when it is off. Empty when unknown.
    QString avdName(const QString &id) const;
    void setAvdName(const QString &id, const QString &avd);

    /// Drops name, icon (and its file) and history of the device.
    void forget(const QString &id);

    /// Icon ready to draw: the custom image or the preset.
    QPixmap icon(const QString &id, int size, qreal devicePixelRatio, const QPalette &palette) const;

    static QStringList presetIds();
    static QString presetValue(const QString &preset);
    /// Preset name from an icon value, empty when the value is not a preset.
    static QString presetOf(const QString &iconValue);
    /// Preset glyph on a rounded square (palette highlight), crisp in light and dark.
    static QPixmap presetPixmap(const QString &preset, int size, qreal devicePixelRatio, const QPalette &palette);
    /// Decodes and checks an image: at most kMaxImageBytes, decodable by QImageReader and not
    /// absurdly large. The result is cropped to a centered square and scaled to at most 256 px.
    static bool loadIconImage(const QString &path, QImage *out, QString *error = nullptr);
    /// Strips control characters, trims and cuts to kMaxNameLength.
    static QString sanitizeName(const QString &name);

signals:
    void profileChanged(const QString &id);
    void knownDevicesChanged();

private:
    QString iconFilePath(const QString &id) const;
    QString dataDir() const;

    QString _settingsPath;
    QString _dataDir;
};

#endif // DEVICE_PROFILES_H
