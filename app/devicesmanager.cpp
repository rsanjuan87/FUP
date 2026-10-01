#include "devicesmanager.h"

DevicesManager::DevicesManager(Config *config, QSystemTrayIcon *tray, QObject *parent)
    : QObject(parent) {
    // QThread(parent) {
    this->tray = tray;
    this->config = config;
    connect(&p, &QProcess::finished, this,
            [this](int exitCode, QProcess::ExitStatus) {
                readOut(exitCode);
            });
}

DevicesManager::~DevicesManager(){
    QStringList keys = devices.keys();
    foreach (QString key, keys) {
        Device *dev = devices.take(key);
        dev->disconnectDevice();
        delete dev;
    }
}

Device *DevicesManager::get(QString id){
    return devices.value(id);
}

void DevicesManager::diconectDevice(QString id){
    Device* dev = devices.take(id);
    if (dev == nullptr)
        return;
    dev->disconnectDevice();
    dev->deleteLater();
}

void DevicesManager::start(){
    if (p.state() != QProcess::NotRunning)
        return;

    p.setProcessChannelMode(QProcess::MergedChannels);
    QStringList params;
    params << "devices" << "-l";
    p.start(config->adbPath(), params);
}

void DevicesManager::readOut(int){
    QString out = QString(p.readAll()).remove("\r");
    QStringList lines = out.split("\n");
    foreach (QString l, lines) {
        if (l.isEmpty() || l.contains("List of devices") || l.contains("* daemon"))
            continue;
        QString line = l;
        while (line.contains("  "))
            line.replace("  ", " ");
        line = line.trimmed();

        const QString key = line.split(" ").first();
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
        connect(dev, &Device::addLauncher, this, &DevicesManager::addLauncherSlot);
        connect(dev, &Device::launchersClearred, this, &DevicesManager::launchersClearredSlot);
        connect(dev, &Device::launchersSet, this, &DevicesManager::launchersSetSlot);

        connect(dev, &Device::appClosed, this, &DevicesManager::appClosedSlot);

        connect(dev, &Device::deviceDisconected, this, &DevicesManager::deviceDisconectedSlot);
        connect(dev, &Device::deviceUpdated, this, &DevicesManager::deviceUpdatedIdSlot);

        devices.insert(key, dev);
        emit deviceAdded(dev);
    }
    QStringList keys = devices.keys();
    if (!out.isEmpty()) {
        foreach (QString key, keys) {
            if (!out.contains(key)) {
                deviceRemovedSlot(key);
                emit deviceRemoved(key);
            }
        }
    }
    emit devicesConnected(devices.values());
}

// void DevicesManager::run(){
    // start();
    // QProcess p;
    // p.setProcessChannelMode(QProcess::MergedChannels);
    // QStringList params;
    // params << "devices" << "-l";
    // p.start(config->adbPath(), params);
    // p.waitForFinished();
    // QString out = QString(p.readAll()).remove("\r");
    // QStringList lines = out.split("\n");


    // foreach (QString l, lines) {
    //     if (l.isEmpty() || l.contains("List of devices") || l.contains("* daemon"))
    //         continue;
    //     else{
    //         Device* dev = new Device(l, config, tray, parent());
    //         // connect(dev, &Device::addLauncher, this, &DevicesManager::addLauncherSlot);
    //         // connect(dev, &Device::launchersClearred, this, &DevicesManager::launchersClearredSlot);
    //         // connect(dev, &Device::launchersSet, this, &DevicesManager::launchersSetSlot);
    //         connect(dev, &Device::deviceDisconected, this, &DevicesManager::deviceDisconectedSlot);
    //         Device *oldDev = devices.value(dev->id());
    //         if (oldDev != nullptr){
    //             if(oldDev->status() == dev->status()) {
    //                 continue;
    //             } else {
    //                 devices.insert(dev->id(), dev);
    //                 emit deviceAdded(dev);
    //             }
    //         } else {
    //             devices.insert(dev->id(), dev);
    //             emit deviceAdded(dev);
    //         }
    //     }
    // }
    // QStringList keys = devices.keys();
    // foreach (QString key , keys) {
    //     if (!out.contains(key)) {
    //         Device *dev = devices.take(key);
    //         QString id = dev->id();
    //         dev->disconnectDevice();
    //         delete dev;
    //         emit deviceRemoved(id);
    //     }
    // }
    // emit devicesConnected(devices.values());
// }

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
        dev->disconnectDevice();
        dev->deleteLater();
    }
}
