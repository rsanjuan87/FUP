#include "devicesmanager.h"
#include "Defs.h"
#include "ws_command_server.h"
#include "wifi_pairing.h"

#include <QHostInfo>

#include <QDateTime>
#include <algorithm>
#include <QProcess>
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

/// `ip:port` (adb over Wi-Fi) or the mDNS name of Wireless debugging; a cable serial has neither.
bool DevicesManager::isNetworkSerial(const QString &key)
{
    return key.contains(QLatin1Char(':')) || key.contains(QLatin1String("._adb-tls"));
}

/// The logical id of a listed phone. Cable serials are their own id (saved settings and pairing
/// tokens are keyed by it). A network listing resolves to the phone's hardware serial, so it joins
/// the cable listing or the Wi-Fi-kept device of the same phone instead of becoming a second one.
QString DevicesManager::logicalIdFor(const QString &key, const QStringList &usbKeys)
{
    if (!isNetworkSerial(key))
        return key;
    const QStringList serials = hardwareSerials(key);
    if (serials.isEmpty())
        return QString();
    for (const QString &serial : serials) {
        if (devices.contains(serial) || usbKeys.contains(serial))
            return serial;
    }
    // The cable serial can differ from both props: compare the props of each cable listing.
    for (const QString &usb : usbKeys) {
        for (const QString &serial : hardwareSerials(usb)) {
            if (serials.contains(serial))
                return usb;
        }
    }
    return serials.first();
}

/// `ro.serialno` and `ro.boot.serialno` of a listed phone (either can be the one adb reports as
/// the cable serial), deduplicated, `ro.serialno` first. Empty when the phone does not answer.
QStringList DevicesManager::hardwareSerials(const QString &adbKey)
{
    const auto cached = serialCache.constFind(adbKey);
    if (cached != serialCache.constEnd())
        return cached.value();
    // A phone that does not answer is not probed again for half a minute (the poll runs on the GUI thread).
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (serialRetryAt.value(adbKey, 0) > now)
        return QStringList();
    QProcess probe;
    probe.start(config->adbPath(), QStringList()
        << "-s" << adbKey << "shell" << "getprop ro.serialno; getprop ro.boot.serialno");
    const bool ok = probe.waitForFinished(4000) && probe.exitCode() == 0;
    if (!ok && probe.state() != QProcess::NotRunning)
        probe.kill();
    static const QRegularExpression valid(QRegularExpression::anchoredPattern(QStringLiteral("[A-Za-z0-9._-]{4,64}")));
    QStringList serials;
    if (ok) {
        for (const QString &line : QString::fromUtf8(probe.readAllStandardOutput()).split(QLatin1Char('\n'))) {
            const QString value = line.trimmed();
            if (valid.match(value).hasMatch() && !serials.contains(value))
                serials << value;
        }
    }
    if (!serials.isEmpty())
        serialCache.insert(adbKey, serials);
    else
        serialRetryAt.insert(adbKey, now + 30000);
    return serials;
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

    // One phone can be listed several times (cable, adb over Wi-Fi as ip:port, the mDNS name of
    // Wireless debugging). Each listing is mapped to the phone's one logical id, and the best
    // transport (cable first) is the one adb commands go to.
    struct Listing {
        QString key;      // the adb serial as listed
        QString line;     // the `adb devices -l` line, rewritten to start with the logical id
        int rank = 0;     // 0 cable, 1 ip:port, 2 mDNS name
    };
    QStringList usbKeys;
    QList<QPair<QString, QString>> raw;   // key, trimmed line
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
        raw.append({key, line.trimmed()});
        if (!isNetworkSerial(key))
            usbKeys << key;
    }

    QMap<QString, Listing> best;   // logical id -> preferred listing
    QMap<QString, QList<Listing>> others;   // logical id -> the other listings, best first
    for (const auto &entry : std::as_const(raw)) {
        const QString &key = entry.first;
        const QString logical = logicalIdFor(key, usbKeys);
        if (logical.isEmpty())
            continue;
        Listing listing;
        listing.key = key;
        listing.line = logical + entry.second.mid(key.size());
        listing.rank = !isNetworkSerial(key) ? 0 : (key.contains(QLatin1String("._adb-tls")) ? 2 : 1);
        const auto it = best.constFind(logical);
        if (it == best.constEnd()) {
            best.insert(logical, listing);
        } else if (listing.rank < it->rank) {
            others[logical].append(it.value());
            best.insert(logical, listing);
        } else {
            others[logical].append(listing);
        }
    }
    for (auto &list : others)
        std::sort(list.begin(), list.end(), [](const Listing &a, const Listing &b) { return a.rank < b.rank; });

    for (auto it = best.constBegin(); it != best.constEnd(); ++it) {
        const QString key = it.key();
        const QString &line = it->line;
        present.insert(key);
        QStringList alternates;
        for (const Listing &other : others.value(key))
            alternates << other.key;

        if (devices.contains(key)) {
            Device *oldDev = devices.value(key);
            // Kept for an immediate switch when the transport in use drops (see Device::init).
            oldDev->setAlternateSerials(alternates);
            if (!oldDev->adbPresent() && !key.startsWith(QLatin1String("wifi-"))) {
                // adb came back for a phone that was only reachable over Wi-Fi.
                oldDev->setLine(line);
                oldDev->setAdbSerial(it->key);
                oldDev->setAdbPresent(true);
                oldDev->connectDevice();
                continue;
            }
            if (oldDev->adbSerial() != it->key)
                oldDev->switchTransport(it->key);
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
        dev->setAdbSerial(it->key);
        dev->setAlternateSerials(alternates);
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
    // Phones without adb (kept by the Wi-Fi link): drop the "connected" mark when they went quiet.
    for (Device *device : std::as_const(devices))
        device->refreshOnline();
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
        QStringList linked = config->uiSetting(QStringLiteral("wifi/linked")).toStringList();
        // Older builds saved a phone under its network adb listing (ip:port, mDNS name): those are
        // the same phone as its cable serial now, so the stale entries go.
        const int before = linked.size();
        linked.erase(std::remove_if(linked.begin(), linked.end(), [](const QString &entry) {
            return isNetworkSerial(entry.section(QLatin1Char('\t'), 0, 0));
        }), linked.end());
        if (linked.size() != before)
            config->setUiSetting(QStringLiteral("wifi/linked"), linked);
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

QString DevicesManager::pairRemote(const QString &deviceId, const QString &name, const QString &maker,
                                   const QString &knownId, QString *pairedId)
{
    if (!Defs::isValidRemoteId(deviceId))
        return QString();
    if (pairedId != nullptr)
        *pairedId = deviceId;
    // A phone that is already a device here (it was connected with adb) keeps that one id: its
    // Wi-Fi link joins the existing device instead of adding a second one.
    Device *known = knownId.isEmpty() ? nullptr : devices.value(knownId, nullptr);
    if (known != nullptr && !Defs::isValidRemoteId(knownId) && config->wifiAutoLink()) {
        config->resetPairing(knownId);
        const QString joined = config->pairingToken(knownId);
        if (devices.contains(deviceId))
            mergeRemote(deviceId, known);
        ws->closeDevice(knownId);   // the phone reconnects with the new token
        markWifiLinked(known);
        if (pairedId != nullptr)
            *pairedId = knownId;
        return joined;
    }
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

/// A Wi-Fi-only entry (`wifi-...`) turned out to be the same phone as `keep`: one device remains.
void DevicesManager::mergeRemote(const QString &remoteId, Device *keep)
{
    if (keep == nullptr || remoteId == keep->id() || !Defs::isValidRemoteId(remoteId)
            || !devices.contains(remoteId))
        return;
    emit deviceRemoved(remoteId);
    deviceRemovedSlot(remoteId);
    forgetRemote(remoteId);
    markWifiLinked(keep);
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
