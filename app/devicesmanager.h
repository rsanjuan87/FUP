#ifndef DEVICESMANAGER_H
#define DEVICESMANAGER_H

#include "Device.h"
#include "config.h"

#include <QObject>
#include <QElapsedTimer>
#include <QProcess>
#include <QSet>
#include <QThread>
#include <QTimer>

class WsCommandServer;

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
};

#endif // DEVICESMANAGER_H
