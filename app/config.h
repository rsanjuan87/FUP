#ifndef CONFIG_H
#define CONFIG_H

#include <QHash>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QVariant>
#include <QSettings>




class AppConfig : public QObject
{
    Q_OBJECT
public:
    explicit AppConfig(QObject *parent = nullptr);
    void toogleEnableCustomScreenSize(bool v){
        if(v){
            _screenSize = _screenSize.remove("!");
        }else{
            _screenSize = "!" + _screenSize;
        }
    }
    QString screenSize(bool forRun = true){
        if (forRun){
            return _screenSize.remove("!");
        }else{
            return _screenSize;
        }
    }

    void screenSize(QString v){
        _screenSize = v;
    }

    void load(QSettings *set){
        _screenSize = set->value("screenSize").toString();
    }

    void save(QSettings *set){
        set->setValue("screenSize", _screenSize);
    }

private:
    QString _screenSize;
};



class DevConfig : public QObject
{
    Q_OBJECT
public:
    explicit DevConfig(QObject * = nullptr) {}
    void toogleEnableCustomScreenSize(bool v) {
        if (v) {
            _screenSize = _screenSize.remove("!");
        } else {
            _screenSize = "!" + _screenSize;
        }
    }
    QString screenSize(bool forRun = true){
        if (forRun){
            return _screenSize.remove("!");
        }else{
            return _screenSize;
        }
    }

    void screenSize(QString v){
        _screenSize = v;
    }

    void load(QSettings *set){
        _screenSize = set->value("screenSize").toString();
        coherenceMode = set->value("coherenceMode").toInt();

        set->beginGroup("apps");
        QStringList akeys = set->childGroups();
        foreach(QString appId, akeys){
            set->beginGroup(appId);
            AppConfig* app = new AppConfig();
            app->load(set);
            apps.insert(appId, app);
            set->endGroup(); // appId
        }
        set->endGroup(); // apps
    }

    void save(QSettings *set){
        set->setValue("screenSize", _screenSize);
        set->setValue("coherenceMode", coherenceMode);

        set->beginGroup("apps");
        QStringList akeys = apps.keys();
        foreach(QString appId, akeys){
            set->beginGroup(appId);
            AppConfig* app = apps.value(appId);
            app->save(set);
            set->endGroup(); // appId
        }
        set->endGroup(); // apps
    }

    int coherenceMode;

    QMap<QString, AppConfig *> apps;

private:
    QString _screenSize;
};

class Config : public QObject
{
    Q_OBJECT
public:
    explicit Config(QObject *parent = nullptr);
    ~Config();
    QString adbPath(bool forRun = true);
    QString scrcpyPath(bool forRun = true);
    QString scrcpyServerPath(bool forRun = true);
    QString customScreenSize(bool forRun = true);
    /// Video codec for mirror windows: "h264" (default), "h265" or "av1". Set `videoCodec`
    /// in the [device] group of the settings file; larger windows need a phone that encodes it.
    QString videoCodec() const { return _videoCodec; }
    /// Resize the virtual display with the window (scrcpy -x). On by default. Phone encoders cap the
    /// video near 1920x1088, so a window larger than that may crop; set `flexDisplay=false` in
    /// [device] for a fixed display scaled to the window.
    bool flexDisplay() const { return _flexDisplay; }
    /// How a mirror window gets its picture (key `renderMode` in [device]):
    ///  "scale"  - scale the video to the window (letterbox); the default.
    ///  "center" - draw the video at its real size, centered, unscaled.
    ///  "force"  - ask for a large resolution with the software encoder, beyond what the
    ///             hardware encoder accepts. Heavy on CPU and may be unstable.
    QString renderMode() const { return _renderMode; }
    void setRenderMode(const QString &v) {
        _renderMode = (v == "center" || v == "force") ? v : QStringLiteral("scale");
    }

    static QString adbDefaultPath;
    static QString scrcpyDefaultPath;
    static QString scrcpyServerDefaultPath;

    //true -> open the apps on new virtual display
    bool coherenceMode = true;

    void setAdbPath(QString v);
    void setScrcpyPath(QString v);
    void setScrcpyServerPath(QString v);
    void customScreenSize(QString v);

    QString screenSize4Pkg(QString devId, QString pkgId);

    void setScreenSize4Pkg(QString devId, QString size, QString pkgId="");

    // --- Per-device settings (Control center). Overrides live in the `[deviceSettings]` group of
    // the same file, key `<percent-encoded serial>/<name>`; a missing key means "use the global
    // value". Names in use: videoCodec, renderMode, flexDisplay, audio ("on"|"off"),
    // notifications, calls, autoReconnect, dpi.default, dpi.main, dpi.desktop.
    // The sizes themselves stay in [devices]/<serial> (screenSize4Pkg).
    QVariant deviceSetting(const QString &devId, const QString &name, const QVariant &defaultValue = QVariant());
    /// An invalid or empty-string value removes the override.
    void setDeviceSetting(const QString &devId, const QString &name, const QVariant &value);
    /// Drops every override of the device (not the sizes, not the pairing).
    void clearDeviceSettings(const QString &devId);
    /// Stored size for the device ("" pkgId) or for a mode / package, empty when none.
    /// Unlike screenSize4Pkg() it never falls back to the device size.
    QString ownScreenSize(const QString &devId, const QString &pkgId = QString());
    /// Package (or mode) id -> size of every per-app override of the device.
    QMap<QString, QString> appScreenSizes(const QString &devId);
    void removeScreenSize4Pkg(const QString &devId, const QString &pkgId = QString());

    /// Effective values: the per-device override when set, else the global one.
    QString videoCodec(const QString &devId);
    QString renderMode(const QString &devId);
    bool flexDisplay(const QString &devId);
    /// Sound of the app windows; global default is "off" while coherenceMode is on.
    bool audioEnabled(const QString &devId);
    /// Coherence mode of a phone: its own "on"/"off" setting, else the global `coherenceMode`.
    bool coherenceEnabled(const QString &devId);
    bool notificationsEnabled(const QString &devId);
    /// Apps whose notifications are not shown for this device (deviceSetting "notifBlocked", comma separated package ids).
    QStringList notificationBlockedApps(const QString &devId);
    bool appNotificationsEnabled(const QString &devId, const QString &pkgId);
    void setAppNotificationsEnabled(const QString &devId, const QString &pkgId, bool enabled);
    bool callsEnabled(const QString &devId);
    /// Virtual desktop: "auto" (FUP's own desktop only when the phone has none), "system" (never
    /// replace the phone's desktop) or "fup" (workaround: always FUP's desktop, freeform enabled).
    QString desktopMode(const QString &devId);
    /// Global: a phone connected over adb also gets the Wi-Fi link and stays connected over Wi-Fi
    /// when the cable or adb goes away. On by default.
    bool wifiAutoLink();
    bool autoReconnect(const QString &devId);
    /// Copy detected OTP codes automatically. Global default on (ui/otpAutoCopy); a device can
    /// force "on" or "off" with the deviceSetting "otpAutoCopy" (missing = use global).
    bool otpAutoCopy();
    void setOtpAutoCopy(bool enabled);
    bool otpAutoCopy(const QString &devId);
    /// 0 = automatic. `mode` is "default", "main" (phone screen) or "desktop".
    int displayDpi(const QString &devId, const QString &mode = QStringLiteral("default"));

    // --- Pairing (contract v2). Stored in the same QSettings file, group "pairing". ---

    /// Token of a device serial, generated (256-bit, base64url) the first time it is asked.
    /// Never log the returned value.
    QString pairingToken(const QString &serial);
    /// Sticky flag: the device already completed one authenticated request, so it is treated
    /// as "enforce" even when authMode is "warn" (no downgrade by omitting the header).
    bool isDeviceV2(const QString &serial);
    void markDeviceV2(const QString &serial);
    /// "warn" (log and accept requests without a valid token) or "enforce" (401).
    /// The default is "warn" during the migration window.
    QString authMode();
    bool authEnforced();
    void setAuthMode(const QString &mode);

    // --- UI settings (popups, calls). Plain keys of the same QSettings file. ---
    // Keys in use: ui/popupCorner, ui/notificationStyle ("popup"|"system"), ui/reducedMotion,
    // ui/popupsPaused, calls/enabled, calls/listenExperimental, calls/promptShown/<serial>,
    // calls/promptNever/<serial> (build serial parts with uiSerialKey()).
    QVariant uiSetting(const QString &key, const QVariant &defaultValue = QVariant());
    QString notificationStyle();
    void setUiSetting(const QString &key, const QVariant &value);
    static QString uiSerialKey(const QString &serial);
    /// Forgets the pairing of a device: new token on the next pairing, sticky v2 flag cleared.
    void resetPairing(const QString &serial);

    // --- Tools (adb, scrcpy, scrcpy-server) download and onboarding. Keys "tools/*" of the same file. ---
    static const QString defaultToolsManifestUrl;
    /// Path of the settings file shared by every Config instance.
    static QString settingsFilePath();
    /// Static access to the plain keys (used by ToolsManager, which has no Config instance).
    static QVariant readSetting(const QString &key, const QVariant &defaultValue = QVariant());
    static void writeSetting(const QString &key, const QVariant &value);
    /// Check for a newer tools release at startup, at most once per 24 h (default true).
    bool checkUpdates();
    void setCheckUpdates(bool v);
    /// HTTPS URL of the remote tools manifest (default `defaultToolsManifestUrl`).
    QString toolsManifestUrl();
    void setToolsManifestUrl(const QString &url);
    /// False until the first-run wizard was finished or skipped.
    bool onboardingDone();
    void setOnboardingDone(bool v);

    // --- fup:// URL launches that the user already approved ("do not ask again"). ---
    bool isUrlLaunchApproved(const QString &deviceId, const QString &pkgId);
    void setUrlLaunchApproved(const QString &deviceId, const QString &pkgId);

public slots:
    void load();
    void save();
private:
    void clearDevs();

#ifdef Q_OS_WIN
    QString _adbPath = "C:/platform-tools/adb.exe";
    QString _scrcpyPath = "C:/scrcpy/scrcpy.exe";
    QString _scrpcyServerPath = "C:/scrcpy/scrcpy-server";
#else
    // Empty values fall back to system adb/scrcpy found in PATH (official scrcpy).
    QString _adbPath = "!adb";
    QString _scrcpyPath = "!scrcpy";
    QString _scrpcyServerPath = "!";
#endif

    QString _customScreenSize = "";
    QString _videoCodec = "h264";
    bool _flexDisplay = true;
    QString _renderMode = "scale";
    QString _authMode = "warn";
    QHash<QString, QString> tokenCache;
    QSet<QString> v2Cache;

    QMap<QString, DevConfig*> devs;


signals:
    void loaded();
    void saved();
};
#endif // CONFIG_H
