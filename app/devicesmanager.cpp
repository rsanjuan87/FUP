#include "devicesmanager.h"
#include "Defs.h"
#include "ws_command_server.h"

#include <QRegularExpression>
#include <QSet>

namespace {
/// A hung `adb devices` is killed after this long so the next poll can run.
constexpr qint64 kPollTimeoutMs = 10000;
}

DevicesManager::DevicesManager(Config *config, QSystemTrayIcon *tray, QObject *parent)
    : QObject(parent) {
    this->tray = tray;
    this->config = config;
    ws = new WsCommandServer(this, this);
    if (!ws->start(static_cast<quint16>(Defs::wsPort)))
        qWarning() << "the command channel (WebSocket) is not available";
    connect(&p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this](int exitCode, QProcess::ExitStatus status) {
                if (status != QProcess::NormalExit) {
                    qWarning() << "adb devices did not finish normally";
                    return;
                }
                readOut(exitCode);
            });
    // Periodic discovery: adb reconnects, Wi-Fi blips and server restarts raise no USB event.
    autoPollTimer.setInterval(kFastPollMs);
    connect(&autoPollTimer, &QTimer::timeout, this, &DevicesManager::autoPollTick);
    autoPollTimer.start();
    connect(&p, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && !adbStartFailureReported) {
            adbStartFailureReported = true;
            qWarning() << "could not start adb:" << this->config->adbPath() << p.errorString();
        }
    });
}

DevicesManager::~DevicesManager(){
    const QStringList keys = devices.keys();
    for (const QString &key : keys) {
        Device *dev = devices.take(key);
        dev->disconnectDevice();
        dev->deleteLater();
    }
}

Device *DevicesManager::get(QString id){
    return devices.value(id);
}

void DevicesManager::diconectDevice(QString id){
    Device* dev = devices.take(id);
    if (dev == nullptr)
        return;
    ws->closeDevice(id);
    dev->disconnectDevice();
    dev->deleteLater();
}

void DevicesManager::autoPollTick(){
    // start() returns at once while an `adb devices` is in flight (and kills a hung one).
    start();
    for (Device *dev : std::as_const(devices))
        dev->ensureReverseRules();
}

void DevicesManager::start(){
    if (p.state() != QProcess::NotRunning) {
        if (pollTimer.isValid() && pollTimer.elapsed() > kPollTimeoutMs) {
            qWarning() << "adb devices is hung, killing it";
            p.kill();
        }
        return;
    }

    p.setProcessChannelMode(QProcess::MergedChannels);
    QStringList params;
    params << "devices" << "-l";
    pollTimer.restart();
    p.start(config->adbPath(), params);
}

void DevicesManager::readOut(int){
    const QString out = QString::fromUtf8(p.readAll()).remove("\r");
    const QStringList lines = out.split("\n");

    // Only "serial<spaces>device ..." lines are connectable devices.
    static const QRegularExpression deviceLine(QStringLiteral("^(\\S+)\\s+(\\S+)(?:\\s.*)?$"));
    QSet<QString> present;
    QSet<QString> waitingForAuth;
    bool changed = false;
    foreach (const QString &l, lines) {
        const QString trimmed = l.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith('*') || trimmed.startsWith("error:")
                || trimmed.startsWith("List of devices") || trimmed.startsWith("adb server"))
            continue;
        const QRegularExpressionMatch m = deviceLine.match(trimmed);
        if (!m.hasMatch())
            continue;
        const QString key = m.captured(1);
        const QString state = m.captured(2);
        if (state == "unauthorized") {
            waitingForAuth.insert(key);
            if (!unauthorizedLogged.contains(key)) {
                unauthorizedLogged.insert(key);
                qWarning() << "device" << key << "is unauthorized: accept the USB debugging prompt on the phone";
            }
            continue;
        }
        if (state != "device")
            continue;

        QString line = trimmed;
        while (line.contains("  "))
            line.replace("  ", " ");
        line = line.trimmed();
        present.insert(key);

        if (devices.contains(key)) {
            Device *oldDev = devices.value(key);
            QString newStatus = "offline";
            if (line.contains(" product:")) {
                const QStringList prefix =
                    line.split(" product:").first().split(" ");
                if (prefix.size() > 1)
                    newStatus = prefix.at(1);
            } else if (line.contains(" transport_id:")) {
                newStatus = line.split(" transport_id:").first().split(" ").last();
            }

            if (oldDev->status() != newStatus)
                oldDev->setLine(line);
            continue;
        }

        Device* dev = new Device(line, config, tray, this);
        dev->setCommandServer(ws);
        connect(dev, &Device::addLauncher, this, &DevicesManager::addLauncherSlot);
        connect(dev, &Device::launchersClearred, this, &DevicesManager::launchersClearredSlot);
        connect(dev, &Device::launchersSet, this, &DevicesManager::launchersSetSlot);

        connect(dev, &Device::appClosed, this, &DevicesManager::appClosedSlot);
        connect(dev, &Device::scrcpyFailed, this, &DevicesManager::scrcpyFailedSlot);

        connect(dev, &Device::deviceDisconected, this, &DevicesManager::deviceDisconectedSlot);
        connect(dev, &Device::deviceUpdated, this, &DevicesManager::deviceUpdatedIdSlot);

        devices.insert(key, dev);
        changed = true;
        emit deviceAdded(dev);
    }
    if (!out.isEmpty() && waitingForAuth.size() != lastUnauthorizedCount) {
        lastUnauthorizedCount = static_cast<int>(waitingForAuth.size());
        emit unauthorizedChanged(lastUnauthorizedCount);
    }
    // Forget serials that were authorized or unplugged so a later prompt is logged again.
    for (auto it = unauthorizedLogged.begin(); it != unauthorizedLogged.end();) {
        if (waitingForAuth.contains(*it))
            ++it;
        else
            it = unauthorizedLogged.erase(it);
    }

    if (!out.isEmpty()) {
        const QStringList keys = devices.keys();
        foreach (const QString &key, keys) {
            if (!present.contains(key)) {
                changed = true;
                // Emit first: the UI still needs the Device to clear its popups.
                emit deviceRemoved(key);
                deviceRemovedSlot(key);
            }
        }
    }
    emit devicesConnected(devices.values());

    // Backoff: 5 s while something is happening or a device is connected, 15 s after 10 quiet
    // polls with no devices at all.
    if (present != lastPresent)
        changed = true;
    lastPresent = present;
    if (changed || !present.isEmpty() || !waitingForAuth.isEmpty())
        idlePolls = 0;
    else if (idlePolls < kIdlePollsBeforeBackoff)
        ++idlePolls;
    autoPollTimer.setInterval(idlePolls >= kIdlePollsBeforeBackoff ? kSlowPollMs : kFastPollMs);
}

quint16 DevicesManager::wsPort() const{
    return ws != nullptr && ws->isListening() ? ws->port() : 0;
}

bool DevicesManager::isEmpty() { return devices.empty(); }


void DevicesManager::addLauncherSlot(LauncherInfo* info, QString id){
    emit addLauncher(info, id);
}

void DevicesManager::launchersClearredSlot(QString id){
    emit launchersClearred(id);
}

void DevicesManager::launchersSetSlot(QSet<LauncherInfo*> set, QString id){
    emit launchersSet(set, id);
}

void DevicesManager::appClosedSlot(QString devId, QString pkgId){
    Device *device = qobject_cast<Device *>(sender());
    if (device == nullptr)
        device = devices.value(devId, nullptr);
    emit appClosed(device, pkgId);
}

void DevicesManager::scrcpyFailedSlot(QString devId, QString pkgId, QString output){
    Device *device = qobject_cast<Device *>(sender());
    if (device == nullptr)
        device = devices.value(devId, nullptr);
    emit scrcpyFailed(device, pkgId, output);
}

void DevicesManager::deviceDisconectedSlot(QString id){
    emit deviceDisconected(id);
}

void DevicesManager::deviceUpdatedIdSlot(QString id){
    Device *dev = devices.value(id);
    if (dev != nullptr)
        emit deviceUpdated(dev);
}

void DevicesManager::deviceRemovedSlot(QString id) {
    if(!devices.contains(id))
        return;
    Device *dev = devices.take(id);
    if (dev != nullptr) {
        ws->closeDevice(id);
        dev->disconnectDevice();
        dev->deleteLater();
    }
}
