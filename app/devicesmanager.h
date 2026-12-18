#ifndef DEVICESMANAGER_H
#define DEVICESMANAGER_H

#include "Device.h"
#include "config.h"

#include <QHash>
#include <QObject>
#include <QElapsedTimer>
#include <QProcess>
#include <QSet>
#include <QThread>
#include <QTimer>

class WsCommandServer;
class WifiPairing;

class DevicesManager : public QObject //Thread
{
    Q_OBJECT
public:
    explicit DevicesManager(Config *config, QSystemTrayIcon *tray, QObject* parent);
    ~DevicesManager();

    bool isEmpty();
    /// Port of the WebSocket command channel, or 0 when it could not start listening.
    quint16 wsPort() const;
    Device* get(QString id);
    QList<Device*> allDevices() const { return devices.values(); }
    void deviceRemovedSlot(QString id);

    // ---- Phones paired over Wi-Fi (no adb) ----
    WifiPairing *wifiPairing() const { return wifi; }
    bool lanEnabled();
    /// Opens (or closes) the HTTP, WebSocket and discovery listeners to the local network.
    void setLanEnabled(bool enabled);
    /// Registers a phone that proved the pairing code. Returns the new token, or an empty
    /// string when the id is not acceptable. A second pairing of the same id rotates the token.
    /// `ip:port` (adb over Wi-Fi) or the mDNS name of Wireless debugging; a cable serial has neither.
    static bool isNetworkSerial(const QString &key);
    QString pairRemote(const QString &deviceId, const QString &name, const QString &maker,
                       const QString &knownId = QString(), QString *pairedId = nullptr);
    void mergeRemote(const QString &remoteId, Device *keep);
    void forgetRemote(const QString &deviceId);
    /// A phone that came in over adb just authenticated over the network: remember it, so it stays
    /// listed (and reachable over Wi-Fi) when adb goes away.
    void markWifiLinked(Device *dev);
public slots:
    void load(){
        // A manual refresh or a USB event: poll now and go back to the fast cadence.
        idlePolls = 0;
        autoPollTimer.setInterval(kFastPollMs);
        start();
    };


    void diconectDevice(QString id);

protected:
    QSystemTrayIcon* tray;
    Config *config;
    QMap<QString, Device*> devices;
    /// Hardware serial of each network adb listing (`ro.serialno`), to tell phones apart.
    QHash<QString, QStringList> serialCache;
    QHash<QString, qint64> serialRetryAt;
    QString logicalIdFor(const QString &key, const QStringList &usbKeys);
    QStringList hardwareSerials(const QString &adbKey);

protected slots:

    void addLauncherSlot(LauncherInfo*, QString );
    void launchersClearredSlot(QString );
    void launchersSetSlot(QSet<LauncherInfo*>, QString);
    void appClosedSlot(QString devId, QString pkgId);
    void scrcpyFailedSlot(QString devId, QString pkgId, QString output);

    void deviceDisconectedSlot(QString);
    void deviceUpdatedIdSlot(QString);

    void start();
    void readOut(int);
    void autoPollTick();
signals:
    void lanEnabledChanged(bool enabled);
    void deviceAdded(Device*);
    void deviceUpdated(Device*);
    void deviceRemoved(QString);
    void devicesConnected(QList<Device*>);


    void addLauncher(LauncherInfo*, QString );
    void launchersClearred(QString );
    void launchersSet(QSet<LauncherInfo*>, QString );

    void appClosed(Device* dev, QString pkgId);
    void scrcpyFailed(Device* dev, QString pkgId, QString output);

    void deviceDisconected(QString);
    /// Number of devices adb lists as "unauthorized"; emitted at the first poll and on every change.
    void unauthorizedChanged(int count);
private:
    QProcess p;
    QElapsedTimer pollTimer;
    QSet<QString> unauthorizedLogged;
    QSet<QString> lastPresent;
    QTimer autoPollTimer;
    int idlePolls = 0;
    int lastUnauthorizedCount = -1;
    static constexpr int kFastPollMs = 5000;
    static constexpr int kSlowPollMs = 15000;
    static constexpr int kIdlePollsBeforeBackoff = 10;
    bool adbStartFailureReported = false;
    WsCommandServer *ws = nullptr;
    WifiPairing *wifi = nullptr;

    Device *createDevice(const QString &line);
    void loadRemoteDevices();
    void saveRemote(const QString &id, const QString &name, const QString &maker);
    static QString remoteLine(const QString &id, const QString &name);
};

#endif // DEVICESMANAGER_H
