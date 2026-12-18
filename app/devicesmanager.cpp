#include "devicesmanager.h"
#include "Defs.h"
#include "ws_command_server.h"
#include "wifi_pairing.h"

#include <QHostInfo>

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
    wifi = new WifiPairing(this);
    loadRemoteDevices();
    if (lanEnabled())
        setLanEnabled(true);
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
            if (!oldDev->adbPresent() && !key.startsWith(QLatin1String("wifi-"))) {
                // adb came back for a phone that was only reachable over Wi-Fi.
                oldDev->setLine(line);
                oldDev->setAdbPresent(true);
                oldDev->connectDevice();
                continue;
            }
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

        Device *dev = createDevice(line);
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
            // Phones paired over Wi-Fi are not listed by adb: they stay until forgotten.
            Device *gone = devices.value(key);
            // Phones paired over Wi-Fi, and phones kept by the Wi-Fi link, are not listed by adb.
            if (!present.contains(key) && gone->wifiLinked() && config->wifiAutoLink()) {
                gone->setAdbPresent(false);
                continue;
            }
            if (!present.contains(key) && !gone->isRemote()) {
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


Device *DevicesManager::createDevice(const QString &line)
{
    Device *dev = new Device(line, config, tray, this);
    dev->setCommandServer(ws);
    connect(dev, &Device::addLauncher, this, &DevicesManager::addLauncherSlot);
    connect(dev, &Device::launchersClearred, this, &DevicesManager::launchersClearredSlot);
    connect(dev, &Device::launchersSet, this, &DevicesManager::launchersSetSlot);
    connect(dev, &Device::appClosed, this, &DevicesManager::appClosedSlot);
    connect(dev, &Device::scrcpyFailed, this, &DevicesManager::scrcpyFailedSlot);
    connect(dev, &Device::deviceDisconected, this, &DevicesManager::deviceDisconectedSlot);
    connect(dev, &Device::deviceUpdated, this, &DevicesManager::deviceUpdatedIdSlot);
    return dev;
}

// ---- Phones paired over Wi-Fi ----

bool DevicesManager::lanEnabled()
{
    return config->uiSetting(QStringLiteral("wifi/enabled"), false).toBool();
}

void DevicesManager::setLanEnabled(bool enabled)
{
    config->setUiSetting(QStringLiteral("wifi/enabled"), enabled);
    if (ws != nullptr)
        ws->setLan(enabled);
    wifi->setEnabled(enabled, WifiPairing::hostName(), static_cast<quint16>(Defs::serverPort),
                     static_cast<quint16>(Defs::wsPort));
    emit lanEnabledChanged(enabled);
}

QString DevicesManager::remoteLine(const QString &id, const QString &name)
{
    QString model = name.simplified();
    model.replace(QLatin1Char(' '), QLatin1Char('_'));
    if (model.isEmpty())
        model = QStringLiteral("Phone");
    return id + QStringLiteral(" device product:wifi model:") + model
           + QStringLiteral(" device:wifi transport_id:0");
}

void DevicesManager::loadRemoteDevices()
{
    const QStringList saved = config->uiSetting(QStringLiteral("wifi/devices")).toStringList();
    // Phones first connected over adb that the Wi-Fi link keeps: they come back without adb.
    if (config->wifiAutoLink()) {
        const QStringList linked = config->uiSetting(QStringLiteral("wifi/linked")).toStringList();
        for (const QString &entry : linked) {
            const QStringList parts = entry.split(QLatin1Char('\t'));
            if (parts.size() < 2 || parts.at(0).isEmpty() || parts.at(0).contains(QLatin1Char(' '))
                    || devices.contains(parts.at(0)))
                continue;
            Device *dev = createDevice(remoteLine(parts.at(0), parts.at(1)));
            dev->setWifiLinked(true);
            dev->setAdbPresent(false);
            dev->setRemoteIdentity(parts.at(1), parts.value(2));
            devices.insert(parts.at(0), dev);
        }
    }
    for (const QString &entry : saved) {
        const QStringList parts = entry.split(QLatin1Char('\t'));
        if (parts.size() < 2 || !Defs::isValidRemoteId(parts.at(0)) || devices.contains(parts.at(0)))
            continue;
        Device *dev = createDevice(remoteLine(parts.at(0), parts.at(1)));
        dev->setRemoteIdentity(parts.at(1), parts.value(2));
        devices.insert(parts.at(0), dev);
    }
}

void DevicesManager::saveRemote(const QString &id, const QString &name, const QString &maker)
{
    QStringList saved = config->uiSetting(QStringLiteral("wifi/devices")).toStringList();
    for (int i = saved.size() - 1; i >= 0; --i) {
        if (saved.at(i).section(QLatin1Char('\t'), 0, 0) == id)
            saved.removeAt(i);
    }
    saved << id + QLatin1Char('\t') + name + QLatin1Char('\t') + maker;
    config->setUiSetting(QStringLiteral("wifi/devices"), saved);
}

QString DevicesManager::pairRemote(const QString &deviceId, const QString &name, const QString &maker)
{
    if (!Defs::isValidRemoteId(deviceId))
        return QString();
    const QString cleanName = name.simplified().left(64);
    const QString cleanMaker = maker.simplified().left(64);
    // A new pairing always gets a fresh token, so a copied old one stops working.
    config->resetPairing(deviceId);
    const QString token = config->pairingToken(deviceId);
    saveRemote(deviceId, cleanName, cleanMaker);

    Device *dev = devices.value(deviceId, nullptr);
    if (dev == nullptr) {
        dev = createDevice(remoteLine(deviceId, cleanName));
        devices.insert(deviceId, dev);
        dev->setRemoteIdentity(cleanName, cleanMaker);
        emit deviceAdded(dev);
    } else {
        dev->setRemoteIdentity(cleanName, cleanMaker);
        ws->closeDevice(deviceId);   // the phone reconnects with the new token
    }
    return token;
}

void DevicesManager::markWifiLinked(Device *dev)
{
    if (dev == nullptr || dev->wifiLinked() || Defs::isValidRemoteId(dev->id()) || !config->wifiAutoLink())
        return;
    dev->setWifiLinked(true);
    QStringList saved = config->uiSetting(QStringLiteral("wifi/linked")).toStringList();
    for (int i = saved.size() - 1; i >= 0; --i) {
        if (saved.at(i).section(QLatin1Char('\t'), 0, 0) == dev->id())
            saved.removeAt(i);
    }
    saved << dev->id() + QLatin1Char('\t') + dev->model() + QLatin1Char('\t') + dev->manufacturer();
    config->setUiSetting(QStringLiteral("wifi/linked"), saved);
}

void DevicesManager::forgetRemote(const QString &deviceId)
{
    QStringList linked = config->uiSetting(QStringLiteral("wifi/linked")).toStringList();
    for (int i = linked.size() - 1; i >= 0; --i) {
        if (linked.at(i).section(QLatin1Char('\t'), 0, 0) == deviceId)
            linked.removeAt(i);
    }
    config->setUiSetting(QStringLiteral("wifi/linked"), linked);
    QStringList saved = config->uiSetting(QStringLiteral("wifi/devices")).toStringList();
    for (int i = saved.size() - 1; i >= 0; --i) {
        if (saved.at(i).section(QLatin1Char('\t'), 0, 0) == deviceId)
            saved.removeAt(i);
    }
    config->setUiSetting(QStringLiteral("wifi/devices"), saved);
    config->resetPairing(deviceId);
}
