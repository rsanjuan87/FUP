#ifndef DEFS_H
#define DEFS_H

#include <QStandardPaths>
#include <QString>

class Defs{
public:

    static QString ActionMainScreen;
    static QString ActionVirtualDesktop;
    static QString ActionAudio;
    /// Audio-only scrcpy of the call audio (experimental "Listen").
    static QString ActionCallAudio;

    static QString KEY_NOTIFICACTION_CHANNEL;
    static QString KEY_PACKAGE_ID;

    static QString KEY_GET_PACKAGES;

    static QString KEY_GET_PACKAGE_INFO;
    static QString KEY_GET_PACKAGE_ICON;

    static QString KEY_GET_LAUNCHERS;
    static QString KEY_GET_LABEL;
    static QString KEY_LAUNCHERS_FILE;

    static QString KEY_SAVED_PACKAGE_ICON;

    static QString KEY_RUN_PACKAGE;

    static QString KEY_START_SERVICE;
    static QString KEY_STOP_SERVICE;

    static QString KEY_LAUCH_ACTIVITY;


    static QString KEY_GET_NOTIFICATIONS_STATUS;
    static QString KEY_GET_REQUEST_NOTIFICATIONS_ACCESS;

    static QString remoteFupDir();
    static QString remoteFupIconsDir();

    static QString getPackagesKey();

    static QString actionHeader(QString);

    static QString localIconsPath(const QString id);
    static QString localWallpaperPath(const QString id);
    static QString localPath(const QString id);
    /// Per-user cache root (FUP_CACHE_DIR override honoured), without the package folder.
    static QString cacheRoot();

    /// Turns a device id (an adb serial, which comes from outside) into one safe path component.
    /// Separators, ':' and control characters become '_' and ".." never survives. The mapping
    /// is deterministic, so the same serial always gives the same folder.
    static QString sanitizeDeviceId(const QString &id);
    /// Creates the folder (and its parents up to the FUP cache root) readable by the owner only.
    static bool ensurePrivateDir(const QString &path);
    /// True for a plain file name that cannot leave its folder: no separators, no ':', no
    /// control characters, not "." or "..".
    static bool isSafePathComponent(const QString &value);
    /// Full path of an icon of the device icons folder, or an empty string when the name is
    /// not a safe component or the file does not exist inside that folder.
    static QString safeIconFile(const QString &deviceId, const QString &name);
    /// True for "<width>x<height>" (digits only, nothing else, not even a trailing newline).
    static bool isValidScreenSize(const QString &value);
    /// True when a Host header only names this machine (DNS rebinding hardening).
    static bool isLocalHostHeader(const QString &hostHeader);
    /// Id of a phone paired over Wi-Fi: "wifi-" plus 8 to 32 letters or digits.
    static bool isValidRemoteId(const QString &id);

    static int serverPort;
    /// Loopback port of the WebSocket command channel (contract v2).
    static int wsPort;

    // Custom URL scheme used by native launchers: fup://launch?device=<id>&pkg=<package>
    static QString UrlScheme;
    static QString UrlHostLaunch;
    /// fup://home?device=<id> opens the Home (launchpad) of a device.
    static QString UrlHostHome;
    // fup://notify: a notifier app left responses (click, action, dismissal) in the inbox folder.
    static QString UrlHostNotify;
};

#endif // DEFS_H
