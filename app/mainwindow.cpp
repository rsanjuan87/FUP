#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "Defs.h"
#include "configdialog.h"

#include <QFileInfo>
#include <QDir>
#include <QDateTime>
#include <QStandardPaths>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QMap>
#include <QStringList>
#include <QToolButton>
#include <QMenu>
#include <QMessageBox>
#include <QApplication>
#include <QPointer>
#include <QSignalBlocker>
#include <QScreen>
#include <QTimer>
#include <QMessageBox>

bool isDarkTheme() {
    QPalette palette = qApp->palette();
    QColor backgroundColor = palette.color(QPalette::Window);
    int brightness = qGray(backgroundColor.rgb());
    return brightness < 128;
}

MainWindow::MainWindow(QSystemTrayIcon *t, QMenu *trayMenu, HttpServer *server, QWidget *parent)    :
    QMainWindow(parent),
    ui(new Ui::MainWindow),
    tray(t),
    trayMenu(trayMenu),
    appsLayout(new WrapLayout(0)),
    server(server)
{
    ui->setupUi(this);
    ui->toolBar->insertWidget(ui->actionCast_main_screen, ui->devices);
    init();
    connect(this, &MainWindow::reloadDevices, this, &MainWindow::loadDevices);

    if(isDarkTheme()){
        ui->actionReload_list->setIcon(QIcon(":/refresh-light"));
        ui->actionSound->setIcon(QIcon(":/imgs/audio-on-light"));
    }

    //getAppList();
    requestAction(Defs::KEY_GET_LAUNCHERS);

    ui->appListLayout->insertLayout(0, appsLayout);
}

MainWindow::~MainWindow()
{
    delete ui;
    delete devicesManager;
    tray->hide();
}

void MainWindow::init(){

    trayMenu->addAction("Reconectar", this, &MainWindow::connectCurrentDevice);
    trayMenu->addSeparator();
    trayMenu->addAction("Mostrar Lanzador", this, SLOT(show()));
    trayMenu->addSeparator();
    trayMenu->addAction("Salir", qApp, SLOT(quit()));

    trayMenu->setDefaultAction(trayMenu->actions().first());

    devicesManager = new DevicesManager(&config, tray, this);
    server->setManager(devicesManager);
    connect(devicesManager, &DevicesManager::deviceAdded, this, &MainWindow::addDevice);
    connect(devicesManager, &DevicesManager::deviceUpdated, this, &MainWindow::addDevice);
    connect(devicesManager, &DevicesManager::deviceRemoved, this, &MainWindow::removeDevice);
    connect(devicesManager, &DevicesManager::deviceDisconected,
            this, &MainWindow::diconectDevice, Qt::UniqueConnection);
    connect(devicesManager, &DevicesManager::appClosed,
            this, &MainWindow::appClosedSlot, Qt::UniqueConnection);

    connect(devicesManager, &DevicesManager::addLauncher, this, &MainWindow::addLauncherSlot);
    connect(devicesManager, &DevicesManager::launchersClearred, this, &MainWindow::launchersClearredSlot);
    connect(devicesManager, &DevicesManager::launchersSet, this, &MainWindow::launchersSetSlot);


    loadDevices();
}

void MainWindow::loadDevices(){
    devicesManager->load();
}

void MainWindow::addDevice(Device* dev){
    if (dev == nullptr)
        return;
    updateNotifStatus();
    QIcon icon(":/imgs/status/"+dev->status());
    for (int i = 0; i < ui->devices->count(); i++) {
        if(ui->devices->itemData(i).toString() == dev->id()){
            ui->devices->setItemText(i, dev->model());
            ui->devices->setItemIcon(i, icon);
            return;
        }
    }

    ui->devices->addItem(icon, dev->model(), dev->id());
}

void MainWindow::removeDevice(QString id){
    const bool wasCurrent = currentDeviceId == id;
    for (int i = 0; i < ui->devices->count(); ++i) {
        QString _id = ui->devices->itemData(i).toString();
        if(_id == id){
            const QSignalBlocker blocker(ui->devices);
            ui->devices->removeItem(i);
            devicesManager->deviceRemovedSlot(id);
            break;
        }
    }

    if(wasCurrent){
        ui->actionCast_main_screen->setChecked(false);
        ui->actionCast_virtual_desktop_size_screen->setChecked(false);
        ui->actionSound->setChecked(false);
        if (ui->devices->count() > 0){
            currentDeviceId = ui->devices->itemData(0).toString();
            ui->devices->setCurrentIndex(0);
        }else{
            currentDeviceId = "";
        }
    }
}

// void MainWindow::loadDeviceslist(QStringList lines){
//     // if (lastDevices == lines){
//     //     return;
//     // }
//     // lastDevices = lines;
//     // ui->devices->clear();
//     // devices.clear();

//     foreach (QString l, lines) {
//         if(l.contains("device ") || l.contains("offline ")){
//             Device* dev = new Device(l, &config, tray);
//             devices.insert(dev->id(), dev);
//             QString status = "";
//             if(l.contains("offline")){
//                 status = ":off";
//             }
//             ui->devices->addItem(dev->id()+status, dev->id());
//         }
//     }
//     if (currentDeviceId.isEmpty() && !devices.isEmpty() ){
//         currentDeviceId = devices.firstKey();
//         on_devices_currentIndexChanged(0);
//     }else{
//         loadLaunchers();
//     }
//     disconnect(deviceListLoader, SIGNAL(devices(QStringList)), this, SLOT(loadDeviceslist(QStringList)));
//     delete deviceListLoader;

//     // connectCurrentDevice();
// }

void MainWindow::connectCurrentDevice()
{
    Device *device = currentDevice();
    if (device == nullptr)
        return;
    device->connectDevice();
    // reloadLaunchers();
}


void MainWindow::requestAction(QString action, std::function<void(QProcess*)> onAdbFinished){
    Device *device = currentDevice();
    if (device == nullptr)
        return;
    return device->requestAction(action, onAdbFinished);
}

void MainWindow::requestAction(QString action, QMap<QString, QString> extras, std::function<void(QProcess*)> onAdbFinished) {
    Device *device = currentDevice();
    if (device == nullptr)
        return;
    return device->requestAction(action, extras, onAdbFinished);
}




//enable access notification
//9 and upper
// adb shell cmd notification allow_listener org.santech.notifyme/org.santech.notifyme.NotificationService
// adb shell cmd notification allow_listener/disallow_listener <package_name/notification_listener_class_name>
// adb shell settings put secure enabled_notification_listeners  <package_name/notification_listener_class_name>

//get current notifications from desktop app
// adb shell dumpsys notification --noredact | sed -n /extras/,/stats/p
// outpput cercano a un json
/** extras={
          android.title=String (Seguridad se está ejecutando)
          android.reduced.images=Boolean (true)
          android.text=String (Presiona para obtener más información o detener la app.)
          android.appInfo=ApplicationInfo (ApplicationInfo{72d36b8 com.miui.securitycenter})
      }
      stats=SingleNotificationStats{posttimeElapsedMs=68120, posttimeToFirstClickMs=-1, posttimeToDismissMs=-1, airtimeCount=0, airtimeMs=0, currentAirtimeStartElapsedMs=-1, airtimeExpandedMs=0, posttimeToFirstVisibleExpansionMs=-1, currentAirtimeExpandedStartElapsedMs=-1, requestedImportance=3, naturalImportance=5, isNoisy=true}
**/


//start broadcast
//adb shell 'am broadcast -a android.intent.action.VIEW -n org.santech.notifyme/org.santech.notifyme.BroadcastReceiver --es sms_body "test from adb"'


void MainWindow::launchersClearredSlot(QString id){
    if (currentDeviceId != "" && currentDevice() != nullptr && currentDevice()->id() != id){
        return;
    }
    // launchers.clear();
    while (QLayoutItem *item = appsLayout->takeAt(0)) {
        if (QWidget *widget = item->widget()) {
            widget->hide();
            // widget->deleteLater();
            delete widget;
        }
        delete item;
    }
    // ui->appListLayout->layout()->removeItem(appsLayout);
    // delete appsLayout;
}

void MainWindow::on_devices_currentIndexChanged(int index)
{
    // if (!currentDeviceId.isEmpty()){
    //     Device* dev = currentDevice();
    //     if(dev != nullptr){
    //         disconnect(dev, SIGNAL(addLauncher(LauncherInfo*,QString)));
    //         disconnect(dev, SIGNAL(launchersClearred(QString)));
    //     }
    // }
    QString id = ui->devices->itemData(index).toString();
    currentDeviceId = id;
    connectCurrentDevice();
    reloadLaunchers();

}


void MainWindow::reloadLaunchers(){
    launchersClearredSlot(currentDeviceId);
    loadLaunchers();
}

void MainWindow::loadLaunchers(){
    Device *device = currentDevice();
    if (device == nullptr)
        return;
    // appsLayout = new WrapLayout(0);
    // ui->appListLayout->insertLayout(0, appsLayout);
    launchersSetSlot(device->launchers(), currentDeviceId);
}

void MainWindow::appClosedSlot(Device *device, QString pkgid){
    if (device == nullptr || device != currentDevice())
        return;
    if(pkgid == Defs::ActionMainScreen){
        ui->actionCast_main_screen->setChecked(false);
    }else if(pkgid == Defs::ActionVirtualDesktop){
        ui->actionCast_virtual_desktop_size_screen->setChecked(false);
    }else{
        device->stopScrcpy(pkgid);
    }
    if(config.coherenceMode && device->scrcpyCount() <= 1){
        device->castAudioStop();
        ui->actionSound->setChecked(false);
    }
}

void MainWindow::launchersSetSlot(QSet<LauncherInfo*> launchers, QString deviceId){
    Device *device = currentDevice();
    if (device == nullptr || deviceId != device->id())
        return;
    foreach (LauncherInfo *info, launchers) {
        addLauncherSlot(info, deviceId);
    }
}

void MainWindow::addLauncherSlot(LauncherInfo* info, QString id){
    Device *device = currentDevice();
    if (device == nullptr || id != device->id())
        return;
    QString iconPath = Defs::localIconsPath(id)+info->pkgId;
    QIcon icon(iconPath);
    for (int i = 0; i < appsLayout->count(); i++) {
        auto item = appsLayout->itemAt(i);
        QWidget* btn = item->widget();
        if (btn->property(Defs::KEY_GET_PACKAGES.toUtf8()) == info->pkgId &&
            btn->property(Defs::KEY_GET_LAUNCHERS.toUtf8()) == info->activityId &&
            btn->property(Defs::KEY_GET_LABEL.toUtf8()) == info->label) {
            return;
        }
    }
    // if(launchers.contains(info))return;
    // launchers.insert(info);
    QToolButton *btn = new QToolButton(0);
    btn->setIcon(icon);
    btn->setIconSize(QSize(56, 56));
    btn->setText(info->label);
    btn->setProperty(Defs::KEY_GET_PACKAGES.toUtf8(), info->pkgId);
    btn->setProperty(Defs::KEY_GET_LAUNCHERS.toUtf8(), info->activityId);
    btn->setProperty(Defs::KEY_GET_LABEL.toUtf8(), info->label);
    btn->setProperty("deviceId", id);
    btn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    btn->setAutoRaise(false);
    btn->setFixedWidth(70);
    btn->setToolTip(info->label);
    connect(btn, &QToolButton::clicked, this, [this, btn]() { onAppClick(btn); });
    btn->setFocusPolicy(Qt::TabFocus);
    appsLayout->addWidget(btn);
}


void MainWindow::onAppClick(QWidget *w){
    if (w == nullptr)
        return;

    QPointer<Device> device = currentDevice();
    if (device.isNull())
        return;

    QString pkgId = w->property(Defs::KEY_GET_PACKAGES.toUtf8()).toString();
    QString actyId = w->property(Defs::KEY_GET_LAUNCHERS.toUtf8()).toString();
    QString actyLabel = w->property(Defs::KEY_GET_LABEL.toUtf8()).toString();
    QString deviceId = w->property("deviceId").toString();
    if(deviceId != currentDeviceId){
        return;
    }
    QString id = pkgId;
    QString label = actyLabel;
    if(config.coherenceMode){
        label = actyLabel;
    }else{
        label = device->model();
        id = Defs::ActionMainScreen;
        ui->actionSound->setChecked(true);
    }


    auto isCurrentDevice = [this, device]() {
        return !device.isNull() && currentDevice() == device.data();
    };
    auto reportDisplayFailure = [this, device, id]() {
        if (!device.isNull()) {
            device->stopScrcpy(id);
            if (config.coherenceMode) {
                device->castAudioStop();
                ui->actionSound->setChecked(false);
            }
            QMessageBox::critical(this, "Error",
                                  "Error creating a display on " + device->id());
        } else {
            QMessageBox::critical(this, "Error", "Error creating a display");
        }
    };
    auto launchOnDisplay = [this, device, pkgId, actyId, isCurrentDevice](
                               const QString &screenId) {
        if (!isCurrentDevice())
            return;

        if (config.coherenceMode) {
            device->castAudioStart();
            ui->actionSound->setChecked(true);
        }

        const QString targetScreenId =
            config.coherenceMode ? screenId : QStringLiteral("0");
        if (!config.coherenceMode) {
            device->runInAdb(
                "am start --display " + targetScreenId + " -n " + pkgId + "/" +
                    actyId,
                [device, pkgId, targetScreenId, actyId,
                 isCurrentDevice](QProcess *p) {
                    if (!isCurrentDevice())
                        return;
                    QString out = QString(p->readAll()).remove("\r");
                    if (out.contains("Exception") || out.contains("Error")) {
                        device->runInAdb(
                            "am start --display " + targetScreenId + " -n " +
                            Defs::KEY_PACKAGE_ID + "/.MainActivity" +
                            " --es package " + pkgId +
                            " --es activity " + actyId +
                            " --es display " + targetScreenId);
                    }
                });
        } else {
            device->runInAdb("am start --display " + targetScreenId + " -n " +
                             Defs::KEY_PACKAGE_ID + "/.MainActivity" +
                             " --es package " + pkgId +
                             " --es activity " + actyId +
                             " --es display " + targetScreenId);
        }
    };

    auto waitForDisplay = [this, device, id, isCurrentDevice,
                           reportDisplayFailure, launchOnDisplay](
                              QPointer<QProcess> process) {
        const qint64 deadline = QDateTime::currentMSecsSinceEpoch() + 5000;
        QPointer<QTimer> pollTimer = new QTimer(this);
        pollTimer->setInterval(100);
        connect(pollTimer, &QTimer::timeout, this,
                [device, id, deadline, pollTimer, isCurrentDevice,
                 reportDisplayFailure, launchOnDisplay, process] {
                    if (!isCurrentDevice()) {
                        if (!device.isNull() && !process.isNull() &&
                            device->scrcpyProcessFor(id) == process.data())
                            device->stopScrcpy(id);
                        if (!pollTimer.isNull())
                            pollTimer->deleteLater();
                        return;
                    }
                    QProcess *currentProcess = device->scrcpyProcessFor(id);
                    if (process.isNull()) {
                        if (currentProcess != nullptr)
                            pollTimer->deleteLater();
                        else {
                            pollTimer->deleteLater();
                            reportDisplayFailure();
                        }
                        return;
                    }
                    if (currentProcess != process.data()) {
                        pollTimer->deleteLater();
                        return;
                    }
                    const QString screenId = device->screenId(id);
                    if (!screenId.isEmpty() && screenId != "0") {
                        pollTimer->deleteLater();
                        launchOnDisplay(screenId);
                        return;
                    }
                    if (device->scrcpyStatus(id) == QProcess::NotRunning ||
                        QDateTime::currentMSecsSinceEpoch() >= deadline) {
                        pollTimer->deleteLater();
                        reportDisplayFailure();
                    }
                });
        pollTimer->start();
    };

    QProcess::ProcessState status = device->scrcpyStatus(id);
    if (status != QProcess::Running) {
        device->stopScrcpy(id);
        if (id == Defs::ActionMainScreen) {
            device->runScrcpy(id, label);
            launchOnDisplay(QStringLiteral("0"));
            return;
        }
        device->runScrcpy(id, label);
        waitForDisplay(device->scrcpyProcessFor(id));
        return;
    }

    if (!isCurrentDevice())
        return;
    if (config.coherenceMode &&
        (device->screenId(id).isEmpty() || device->screenId(id) == "0")) {
        waitForDisplay(device->scrcpyProcessFor(id));
        return;
    }
    device->raiseWindow(id, label);
    launchOnDisplay(device->screenId(id));

}

void MainWindow::diconectDevice(QString id){
    const bool wasCurrent = currentDeviceId == id;
    devicesManager->diconectDevice(id);
    {
        const QSignalBlocker blocker(ui->devices);
        int index = 0;
        for (; index < ui->devices->count(); index++) {
            if(ui->devices->itemData(index) == id){
                ui->devices->removeItem(index);
                break;
            }
        }
    }
    if(wasCurrent){
        launchersClearredSlot(id);
        currentDeviceId.clear();
        ui->actionCast_main_screen->setChecked(false);
        ui->actionCast_virtual_desktop_size_screen->setChecked(false);
        ui->actionSound->setChecked(false);
        if (ui->devices->count() > 0) {
            currentDeviceId = ui->devices->itemData(0).toString();
            ui->devices->setCurrentIndex(0);
        }
    }
}

Device* MainWindow::currentDevice(){
    if (currentDeviceId.isEmpty() || devicesManager == nullptr)
        return nullptr;
    return devicesManager->get(currentDeviceId);
}

void MainWindow::on_devices_activated(int index)
{
    on_devices_currentIndexChanged(index);
}


void MainWindow::on_actionCast_main_screen_toggled(bool v)
{
    Device *device = currentDevice();
    if (device == nullptr)
        return;
    if(v){
        device->runScrcpy(Defs::ActionMainScreen);
    }else{
        device->stopScrcpy(Defs::ActionMainScreen);
    }
}



void MainWindow::on_actionCast_virtual_desktop_size_screen_toggled(bool v)
{
    Device *device = currentDevice();
    if (device == nullptr)
        return;
    if(v){
        device->runScrcpy(Defs::ActionVirtualDesktop, "Desktop");
    }else{
        device->stopScrcpy(Defs::ActionVirtualDesktop);
    }
}

void MainWindow::on_actionSound_toggled(bool v) {
    Device *device = currentDevice();
    if (device == nullptr)
        return;
    if (v) {
        device->castAudioStart();
    } else {
        device->castAudioStop();
    }
}

void MainWindow::on_actionClear_cache_triggered() {
    QDir().remove(Defs::localPath(""));
}

void MainWindow::requestLoadDevices() { emit reloadDevices(); }

void MainWindow::on_actionSettings_triggered() {
    ConfigDialog configDlg;
    if(configDlg.exec()){
        config.load();
    }
}

void MainWindow::on_actionExit_triggered()
{
    exit(0);
}

void MainWindow::updateNotifStatus(){
    Device* dev = currentDevice();
    if(dev == nullptr)
        return;
    bool allowed =  dev->allowedAccessNotif();
    bool notifHere = dev->notifHere;
    ui->actionNotifications->setChecked(notifHere && allowed);

    ui->actionNotifications->setIcon(QIcon(
        allowed?
            ":/imgs/notif_on.png":
            ":/imgs/notif_warn.png"
        )
                                     );
}


void MainWindow::on_actionNotifications_triggered(bool checked)
{
    QPointer<Device> device = currentDevice();
    if (device.isNull())
        return;
    device->notifHere = !device->notifHere;
    updateNotifStatus();
    if(!device->allowedAccessNotif() && checked &&
        (QMessageBox::question(this, "Notification service",
                               "For this action you need to allow to access to notification on your device") == QMessageBox::Yes)){

        //"com.android.settings/.Settings$NotificationListenerSettingsActivity";

        QWidget w;
        w.setProperty(Defs::KEY_GET_PACKAGES.toUtf8(), "com.android.settings");
        w.setProperty(Defs::KEY_GET_LAUNCHERS.toUtf8(), "com.android.settings.Settings/$NotificationListenerSettingsActivity");
        w.setProperty(Defs::KEY_GET_LABEL.toUtf8(), "Allow Notifications Access");
        w.setProperty("deviceId", currentDeviceId);
        onAppClick(&w);
        if (!device.isNull() && currentDevice() == device.data())
            device->requestNotificationsAccess();
        return;
    }
}
