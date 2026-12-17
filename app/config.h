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
    void setUiSetting(const QString &key, const QVariant &value);
    static QString uiSerialKey(const QString &serial);
    /// Forgets the pairing of a device: new token on the next pairing, sticky v2 flag cleared.
    void resetPairing(const QString &serial);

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
