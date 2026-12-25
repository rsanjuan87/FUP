#ifndef DEVICE_H
#define DEVICE_H

#include <QElapsedTimer>
#include <QFileInfo>
#include <QHash>
#include <QJsonObject>
#include <QMap>
#include <QProcess>
#include <QToolButton>
#include <QDir>
#include <QDebug>
#include <QMap>
#include <QProcess>
#include <QString>
#include <QThread>
#include <functional>
#include <memory>

#include "AppAdder.h"
#include "config.h"
#include "models/launcherinfo.h"
#include "notificationhelper.h"
#include "pairing_auth.h"

class WsCommandServer;





class Device : public QObject {

    Q_OBJECT

public:
    //from adb devices -l
    explicit Device(QString line, Config* conf, QSystemTrayIcon *t, QObject* parent);
    ~Device();
    QString screenSize(QString screenId = "0");
    QString screenDpi(QString screenId = "0");
    QSet<LauncherInfo*> launchers();

    QString id() const;
    /// True for a phone paired over Wi-Fi (id "wifi-..."): no adb, no scrcpy, only HTTP and WebSocket.
    bool isRemote() const { return _line.startsWith(QLatin1String("wifi-")) || !_adbPresent; }
    /// A phone first connected over adb that the Wi-Fi link keeps alive: adb may be gone while it stays
    /// reachable over Wi-Fi.
    bool wifiLinked() const { return _wifiLinked; }
    void setWifiLinked(bool linked) { _wifiLinked = linked; }
    bool adbPresent() const { return _adbPresent; }
    /// True while the phone can be reached: listed by adb, or (without adb) its command channel is
    /// up or it talked to the desktop in the last few minutes. A phone that left the network
    /// (Wi-Fi link kept it listed) is offline here.
    bool online();
    /// The phone sent something to the desktop (HTTP request): it is reachable.
    void touchContact();
    /// Re-evaluates online() and tells the UI when it changed.
    void refreshOnline();
    void setAdbPresent(bool present);
    /// Name and maker the remote phone reported when it paired.
    void setRemoteIdentity(const QString &name, const QString &manufacturer);
    QString status();
    QString product();
    QString device();
    QString model();
    QString transportId();
    /// Identity reported by the phone itself (empty when unknown): user-visible device name
    /// (`settings get global device_name`), manufacturer, brand and marketing model.
    QString deviceName() const { return _deviceName; }
    QString manufacturer() const { return _manufacturer; }
    QString brand() const { return _brand; }
    QString marketName() const { return _marketName; }
    /// Re-reads the identity from adb (called on connect). Emits identityChanged() when it differs.
    void refreshIdentity();
    void setLine(QString line);
    bool nulled();
    void castAudioStart(){
        QStringList params;
        params << "--no-video" << "--no-control" << "--no-window";
        runScrcpy(Defs::ActionAudio, Defs::ActionAudio, params);
    }
    void castAudioStop() {
        stopScrcpy(Defs::ActionAudio);
    }
    /// True for an Android package name (letters, digits, '_' and at least one dot).
    /// Special FUP ids such as "_mainScreen" are not packages.
    static bool isValidPackageId(const QString &pkgId);
    /// Activity class names: dotted/nested identifiers only (used as an adb argument).
    static bool isValidActivityName(const QString &name);
    /// Handles the phone's "launch_on_display" request from FUP Desktop: starts pkg/activity on
    /// the display of this device's "_desktop" window. Returns an empty string on success or a
    /// short error name.
    /// True when the phone brings its own desktop mode (freeform windows / desktop on external
    /// displays). Probed once over adb and cached.
    bool systemHasDesktopMode();
    /// Whether the virtual desktop window gets FUP's own shell: per the device setting, and in
    /// automatic mode only when the phone has no desktop of its own.
    bool useFupDesktopShell();
    /// Window controls of the FUP desktop shell (phones without a desktop mode of their own): moves,
    /// snaps, maximizes or closes the app's window on the desktop display. Returns an empty string
    /// when started, or a short error name.
    QString windowAction(const QString &pkg, const QString &action, int displayId);
    QString launchOnDesktopDisplay(const QString &pkg, const QString &activity, int displayId);
    /// True when the package is in the launcher list this device pushed.
    /// Starts the launcher activity of a package on the main display.
    void launchApp(const QString &pkgId);
    int scrcpyCount();
    void processLaunchers(const QString strJson);
    /// Returns false when the icon could not be stored.
    bool saveIcon(const QString fileName, const QByteArray body);
    /// True when the stored icon already has exactly these bytes.
    bool checkIcon(const QString fileName, const QByteArray &body);
    /// Stores the phone wallpaper (JPEG bytes) in the per-device cache. Returns false when the
    /// image is invalid or could not be written; `changed` is false when the bytes were identical.
    bool saveWallpaper(const QByteArray &body, bool *changed = nullptr);
    QProcess *scrcpyProcessFor(const QString &pkgId) const;
    /// Number of scrcpy windows started by FUP that are still running.
    int runningScrcpyCount() const;
    /// Ends every scrcpy window started by FUP.
    void killScrcpy();
    /// Stops managing the scrcpy windows (FUP is quitting) and leaves them running.
    void releaseScrcpy();
    void parseNotif(const QString body, QString deviceId);
    void parseStatus(const QString);
    void requestNotificationsAccess();

    // ---- Contract v2: pairing token (HTTP and WebSocket share these checks) ----

    enum class TokenCheck { Ok, Missing, Bad };
    /// Compares a presented token with the stored one (SHA-256 of both, constant time).
    TokenCheck checkToken(const QString &presented);
    /// An authenticated request arrived: the device is v2 from now on (sticky flag).
    void markAuthenticated();
    /// True while requests without a valid token are still accepted: authMode is "warn" and
    /// the device never authenticated before.
    bool legacyWindowOpen();
    /// A request without a valid token AND without any v2 marker (no X-FUP-Contract >= 2, no
    /// X-FUP-Token) was accepted in warn mode: the phone runs the v1 app (pairing state Legacy).
    /// A v2 phone that has no token yet must not call this: it stays Pending.
    void noteLegacyRequest();
    AuthFailureLimiter &authLimiter() { return limiter; }
    /// True at most once a minute, to keep "accepted without token" out of the log flood.
    bool shouldLogLegacyRequest();
    /// Sends the pairing token with the DUMP-protected broadcast. Unless force is true it is
    /// rate limited to once per 30 seconds (used when a request came with a bad token).
    void sendPair(bool force);
    /// "Pair" pressed by the user. With adb it sends the token to the phone; a phone that is only
    /// reachable over the network cannot receive an adb broadcast, so it needs a new code instead
    /// (emits networkPairingNeeded).
    void pairFromUser();
    /// Re-creates the two `adb reverse` rules (HTTP and WebSocket) when the phone lost them, for
    /// example after an adb server restart. Asynchronous and throttled to one check per 30 s.
    void ensureReverseRules();
    /// Asks the app to reopen its WebSocket (after process death or replug). Rate limited.
    void sendWake();
    /// Over adb: tells the phone where this computer is on the Wi-Fi network (LAN mode only).
    void sendWifiLocation();
    /// Shows one tray warning (plain text).
    void warnTray(const QString &title, const QString &text);
    /// Stores what the phone reported in POST /hello.
    void setPhoneHello(int contract, const QString &appVersion, int sdk, const QJsonObject &capabilities);
    int phoneContract() const { return _phoneContract; }
    int phoneSdk() const { return _phoneSdk; }
    /// IPv4 address the phone last reached the desktop from over the network (empty over adb).
    /// The adb serial commands are sent to: the USB serial, or `ip:port` / the mDNS name when the
    /// phone is only reachable over adb Wi-Fi. `id()` stays the one logical id of the phone.
    QString adbSerial() const;
    void setAdbSerial(const QString &serial);
    /// Other adb listings of this phone (best first); used to fail over when the current one drops.
    void setAlternateSerials(const QStringList &serials) { _alternateSerials = serials; }
    /// Moves a running phone to another adb transport (cable unplugged, wireless connected...).
    void switchTransport(const QString &serial);
    QString peerAddress() const { return _peerAddress; }
    void setPeerAddress(const QString &address) { _peerAddress = address; }
    QJsonObject phoneCapabilities() const { return _phoneCapabilities; }

    // ---- Contract v2: command channel (WebSocket) ----

    struct CommandResult {
        QString id;      ///< Empty when nothing was sent.
        bool ok = false;
        QString error;   ///< Contract error name, or "timeout", "not_connected", "closed".
        QString detail;
    };
    using CommandCallback = std::function<void(const CommandResult &)>;

    void setCommandServer(WsCommandServer *server) { commandServer = server; }
    bool commandChannelUp() const { return _commandChannelUp; }
    /// Sends a command and reports exactly one result, through the callback and through
    /// commandFinished(), always asynchronously. Returns the command id, or an empty string
    /// when nothing could be sent (the failure result is still delivered). timeoutMs <= 0
    /// uses the contract default (5 s, 3 s for call commands).
    QString sendCommand(const QString &type, const QJsonObject &fields = QJsonObject(),
                        CommandCallback callback = nullptr, int timeoutMs = 0);
    /// `key` is the raw notification key of the phone (NotificationHelper::Entry::key).
    QString notificationAction(const QString &key, int index, const QString &reply = QString(),
                               qint64 postTime = 0, CommandCallback callback = nullptr);
    QString dismissNotification(const QString &key, CommandCallback callback = nullptr);
    /// Fires what a tap on the notification opens on the phone (its content intent) on `displayId`
    /// (0 = the main display). Used so the app opens on its scrcpy virtual display.
    QString openNotification(const QString &key, int displayId, CommandCallback callback = nullptr);
    /// Id of the virtual display of the running scrcpy window of `pkgId`; 0 when there is none
    /// (or it is not known yet, see virtualDisplayReady).
    int virtualDisplayId(const QString &pkgId) const;
    QString answerCall(const QString &callId, CommandCallback callback = nullptr);
    QString rejectCall(const QString &callId, CommandCallback callback = nullptr);
    QString hangupCall(const QString &callId, CommandCallback callback = nullptr);

    // Called by WsCommandServer.
    void setCommandChannelUp(bool up);
    void handleCommandResult(const CommandResult &result);
    void handleCallState(const QJsonObject &message);

    // ---- UI support ----

    enum class PairingState { Unpaired, Pending, Paired, Legacy };
    /// Derived from what the desktop saw: sticky authenticated flag (Paired), a pair
    /// broadcast sent but no authenticated request yet (Pending), requests without a token
    /// from a phone that never got one (Legacy), otherwise Unpaired.
    PairingState pairingState();
    /// Forgets the pairing token and closes the command channel of this device.
    void unpair();
    Config *settings() const { return config; }
    NotificationHelper::Route notificationRoute(bool hasOtp = false, const QString &pkgId = QString());
    /// Experimental: call audio on this computer through an audio-only scrcpy process.
    bool callListenRunning() const;
    void startCallListen();
    void stopCallListen();

    NotificationHelper *notifications() const { return notifHelper.get(); }

    bool notifHere = true;
public slots:

    void connectDevice();
    void openWifiAdbPort();
    void resumeHelper();
    /// Grants the companion's permissions over adb (notifications, calls, listener, install, overlay).
    void grantCompanionPermissions();
    void disconnectDevice();
    void requestAction(QString action, std::function<void(QProcess*)> onAdbFinished = nullptr);
    void requestAction(QString action, QMap<QString, QString> extras, std::function<void (QProcess *)> onAdbFinished = nullptr);
    /// Same, with extras that travel as integers (`--ei`).
    void requestAction(QString action, QMap<QString, QString> extras, QMap<QString, int> intExtras,
                       std::function<void (QProcess *)> onAdbFinished);
    void init();
    void readLogcat();
    void runInAdb(QString shell, std::function<void(QProcess* p)> onAdbFinished = nullptr);

    void parseMessages(QStringList out);

    void runScrcpy(QString pkgId, QString title = "", QStringList params = QStringList(), QString screenSize="");
    void stopScrcpy(QString pkgId);
    QProcess::ProcessState scrcpyStatus(QString pkgId);
    void startExitWatcher(QProcess *scrcpy, const QString &pkgId, const QString &line);

    void addedLauncherSlot(LauncherInfo *info);
    void launchersSetSlot(QSet<LauncherInfo *> list);
    void Cleared();

    void raiseWindow(QString title, int pid);
    void raiseWindow(QString pkgid, QString title);

    void setAllowedNotif(bool tf);
    bool allowedAccessNotif();
private:
    //loaded from adb
    QString _screenDpi;

    QProcess logcat;
    QMap<QString, QProcess*> scrcpyProcess;
    AppAdder *appAdder = nullptr;
    std::unique_ptr<NotificationHelper> notifHelper;

    QString _line;
    bool _adbPresent = true;
    QElapsedTimer _contact;
    bool _lastOnline = true;
    bool _wifiLinked = false;
    int _systemDesktop = -1;   ///< -1 unknown, 0 no, 1 yes
    QString _deviceName;
    QString _manufacturer;
    QString _brand;
    QString _marketName;
    Config* config;
    bool allowAccessToNotif = false;
    bool disconnecting = false;
    QElapsedTimer reverseCheckTimer;

    AuthFailureLimiter limiter;
    qint64 lastPairMs = -1000000;
    qint64 lastWakeMs = -1000000;
    qint64 lastLegacyLogMs = -1000000;
    int _phoneContract = 1;
    int _phoneSdk = 0;
    QString _peerAddress;
    QString _adbSerial;
    QStringList _alternateSerials;
    QJsonObject _phoneCapabilities;
    WsCommandServer *commandServer = nullptr;
    bool _commandChannelUp = false;
    QHash<QString, CommandCallback> pendingCallbacks;
    bool callActive = false;
    bool pairSent = false;
    bool unpairedByUser = false;
    bool legacyRequestSeen = false;
    bool lastWsUp = false;
    PairingState lastPairingState = PairingState::Unpaired;
    void refreshPairing();
    QString activeCallId;
    void deliverCommandFailure(const CommandResult &result, const CommandCallback &callback);

    void readScrcpyOutput(QProcess *scrcpy, QString pkgId, bool flush = false);
    /// Starts the FUP Desktop shell on the display scrcpy just created for the "_desktop" window.
    void startDesktopShell(QProcess *scrcpy, const QString &line);
    /// Starts an adb process without blocking. onAdbFinished runs (queued) once it ends.
    void startAdb(const QStringList &params, std::function<void(QProcess*)> onAdbFinished);
    /// Reads the density of the main display without blocking.
    void loadDpiAsync();
    /// While an app (or the phone screen) is shown in a window the phone must not turn its screen
    /// off and lock: the screen timeout is raised and "stay on while plugged in" set, and the
    /// phone's own values come back when the last window closes (they are kept in the per-device
    /// settings meanwhile, so a crash of FUP does not leave the phone awake for good).
    void updateKeepAwake(bool blocking = false);
    int shownWindowCount() const;
    bool _keepAwakeApplied = false;
signals:
    void addLauncher(LauncherInfo*, QString );
    void launchersClearred(QString );
    void launchersSet(QSet<LauncherInfo*>, QString );

    void appClosed(QString id, QString pkgid);
    /// scrcpy could not start or exited with an error right after starting.
    void scrcpyFailed(QString id, QString pkgid, QString output);

    void deviceDisconected(QString id);
    void deviceUpdated(QString id);
    /// Pairing state or WebSocket state changed (see pairingState(), commandChannelUp()).
    void pairingChanged();
    void networkPairingNeeded(const QString &id);
    /// The name, manufacturer, brand or model read from the phone changed.
    void identityChanged();
    /// The cached wallpaper of the phone was created or replaced.
    void wallpaperChanged();

    /// Forwarded from the notification parser (contract v1 and v2 payloads).
    void notificationPosted(const NotificationHelper::Entry &entry, bool isUpdate);
    void notificationRemoved(const QString &identity);
    /// The scrcpy window of `pkgId` reported the id of its virtual display.
    void virtualDisplayReady(QString pkgId, int displayId);
    /// The phone reported its capabilities (POST /hello).
    void helloReceived(int contract, QJsonObject capabilities);
    /// The WebSocket command channel opened or closed.
    void commandChannelChanged(bool up);
    /// Result of every command sent with sendCommand(), also failures (timeout, no channel).
    void commandFinished(Device::CommandResult result);
    /// Call event from the phone. state: ringing, offhook or idle. Texts are plain text from the
    /// phone: show them as plain text only.
    /// State of an install the phone does from a file shared over Wi-Fi: downloading, confirm, done, failed.
    void installStateChanged(QString share, QString state, QString error);
    void callStateChanged(QString state, QString direction, QString number, QString displayName,
                          QString callId, qint64 timestamp);

protected slots:
    void deviceDisconectedSlot();

};

Q_DECLARE_METATYPE(Device::CommandResult)

#endif // DEVICE_H
