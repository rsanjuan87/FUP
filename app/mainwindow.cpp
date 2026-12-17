#include "mainwindow.h"
#include <QPushButton>
#include "ui_mainwindow.h"
#include "Defs.h"
#include "configdialog.h"
#include "call_permission_dialog.h"
#include "popup_style.h"
#include "application.h"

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
#include <QCheckBox>
#include <QMessageBox>
#include <QApplication>
#include <QPointer>
#include <QSignalBlocker>
#include <QScopeGuard>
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
    // The .ui file carries the placeholder "MainWindow"; the product name is not translated.
    setWindowTitle(QStringLiteral("FUP"));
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
    // Popups are parentless top-level windows: close them while the stack is still alive.
    qDeleteAll(callPopups);
    callPopups.clear();
    delete ui;
    delete devicesManager;
    tray->hide();
}

void MainWindow::init(){

    trayMenu->addAction("Reconectar", this, &MainWindow::connectCurrentDevice);
    trayMenu->addSeparator();
    trayMenu->addAction("Mostrar Lanzador", this, SLOT(show()));
    trayMenu->addSeparator();
    // Explicit and off by default: nothing is written to the user's applications folder
    // until one of these is chosen.
    nativeLaunchers = NativeLauncherWriter::create();
    if (nativeLaunchers->isSupported()) {
        trayMenu->addAction("Crear lanzadores nativos", this, &MainWindow::createNativeLaunchers);
        trayMenu->addAction("Quitar lanzadores nativos", this, &MainWindow::removeNativeLaunchers);
        trayMenu->addSeparator();
    }
    trayMenu->addAction("Salir", this, [this]() {
        if (confirmQuit())
            qApp->quit();
    });

    trayMenu->setDefaultAction(trayMenu->actions().first());
    setupPopupUi();

    devicesManager = new DevicesManager(&config, tray, this);
    server->setManager(devicesManager);
    connect(devicesManager, &DevicesManager::deviceAdded, this, &MainWindow::addDevice);
    connect(devicesManager, &DevicesManager::deviceUpdated, this, &MainWindow::addDevice);
    connect(devicesManager, &DevicesManager::deviceRemoved, this, &MainWindow::removeDevice);
    connect(devicesManager, &DevicesManager::deviceDisconected,
            this, &MainWindow::diconectDevice, Qt::UniqueConnection);
    connect(devicesManager, &DevicesManager::appClosed,
            this, &MainWindow::appClosedSlot, Qt::UniqueConnection);
    connect(devicesManager, &DevicesManager::scrcpyFailed,
            this, &MainWindow::scrcpyFailedSlot, Qt::UniqueConnection);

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
    hookDevice(dev);
    QIcon icon(":/imgs/status/"+dev->status());
    for (int i = 0; i < ui->devices->count(); i++) {
        if(ui->devices->itemData(i).toString() == dev->id()){
            ui->devices->setItemText(i, dev->model());
            ui->devices->setItemIcon(i, icon);
            refreshStatusStrip();
            refreshCallPopupNames();
            return;
        }
    }

    ui->devices->addItem(icon, dev->model(), dev->id());
    refreshStatusStrip();
    refreshCallPopupNames();
    // A new phone is set up at once (install, permissions, pairing), not only when selected.
    QPointer<Device> guard(dev);
    QTimer::singleShot(0, this, [guard]() {
        if (!guard.isNull())
            guard->connectDevice();
    });
}

void MainWindow::removeDevice(QString id){
    unhookDevice(id);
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
    refreshStatusStrip();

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
    if (pkgid == Defs::ActionCallAudio)
        return; // call "Listen" audio: handled by the call panel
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
    // A pending fup:// request may be waiting for exactly this launcher list.
    const auto retry = qScopeGuard([this] { retryPendingLaunch(); });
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
            if (auto *toolButton = qobject_cast<QToolButton *>(btn))
                toolButton->setIcon(icon);
            return;
        }
    }
    // if(launchers.contains(info))return;
    // launchers.insert(info);
    QToolButton *btn = new QToolButton(0);
    btn->setIcon(icon);
    btn->setIconSize(QSize(56, 56));
    // The label comes from the phone: '&' would be read as a mnemonic.
    QString shownLabel = info->label;
    shownLabel.replace("&", "&&");
    btn->setText(shownLabel);
    btn->setProperty(Defs::KEY_GET_PACKAGES.toUtf8(), info->pkgId);
    btn->setProperty(Defs::KEY_GET_LAUNCHERS.toUtf8(), info->activityId);
    btn->setProperty(Defs::KEY_GET_LABEL.toUtf8(), info->label);
    btn->setProperty("deviceId", id);
    btn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    btn->setAutoRaise(false);
    btn->setFixedWidth(70);
    // Tooltips auto-detect rich text: the phone text is escaped and wrapped so it stays plain.
    btn->setToolTip("<span>" + info->label.toHtmlEscaped() + "</span>");
    connect(btn, &QToolButton::clicked, this, [this, btn]() { onAppClick(btn); });
    btn->setFocusPolicy(Qt::TabFocus);
    appsLayout->addWidget(btn);
}


void MainWindow::onAppClick(QWidget *w){
    if (w == nullptr)
        return;

    const QString pkgId = w->property(Defs::KEY_GET_PACKAGES.toUtf8()).toString();
    const QString actyLabel = w->property(Defs::KEY_GET_LABEL.toUtf8()).toString();
    const QString deviceId = w->property("deviceId").toString();
    launchApp(deviceId, pkgId, actyLabel);
}

void MainWindow::launchApp(const QString &deviceId, const QString &pkgId, const QString &actyLabel){
    QPointer<Device> device = currentDevice();
    if (device.isNull())
        return;

    if (deviceId != currentDeviceId)
        return;

    // The package id arrives from the phone: only a valid package name goes any further.
    if (!Device::isValidPackageId(pkgId)) {
        qWarning() << "ignoring launcher with invalid package id" << pkgId;
        return;
    }

    // Coherence mode: one scrcpy window and virtual display per app.
    // Otherwise the app opens on the mirrored main screen.
    const QString id = config.coherenceMode ? pkgId : Defs::ActionMainScreen;
    const QString label = config.coherenceMode ? actyLabel : device->model();
    if (!config.coherenceMode)
        ui->actionSound->setChecked(true);

    if (device->scrcpyStatus(id) == QProcess::Running) {
        device->raiseWindow(id, label);
        if (!config.coherenceMode)
            device->launchApp(pkgId);
        return;
    }

    device->stopScrcpy(id);
    if (config.coherenceMode) {
        device->castAudioStart();
        ui->actionSound->setChecked(true);
        // runScrcpy asks scrcpy for a new display and starts the app on it.
        device->runScrcpy(id, label);
    } else {
        device->runScrcpy(id, label, QStringList() << "--start-app=" + pkgId);
    }
}

// Returns true when the request was handled (started or definitively rejected).
bool MainWindow::tryLaunch(const QString &deviceId, const QString &pkgId){
    if (!Device::isValidPackageId(pkgId))
        return true;

    int index = -1;
    for (int i = 0; i < ui->devices->count(); ++i) {
        if (ui->devices->itemData(i).toString() == deviceId) {
            index = i;
            break;
        }
    }
    if (index < 0)
        return false;

    if (deviceId != currentDeviceId)
        ui->devices->setCurrentIndex(index);
    Device *device = currentDevice();
    if (device == nullptr || device->id() != deviceId)
        return false;

    QString label;
    bool found = false;
    foreach (LauncherInfo *info, device->launchers()) {
        if (info->pkgId == pkgId) {
            label = info->label;
            found = true;
            break;
        }
    }
    if (!found)
        return false;

    // Opened without asking: the link is the user's own launcher. Package ids are validated and
    // requests are rate limited before this point.
    launchApp(deviceId, pkgId, label);
    return true;
}

void MainWindow::confirmUrlLaunch(const QString &deviceId, const QString &pkgId, const QString &label){
    if (confirmingLaunch) {
        qWarning() << "fup:// launch ignored: another confirmation is open";
        return;
    }
    Device *device = currentDevice();
    const QString deviceName = device != nullptr ? device->model() : deviceId;

    confirmingLaunch = true;
    QMessageBox *box = new QMessageBox(QMessageBox::Question, "FUP",
                                       QString(), QMessageBox::Yes | QMessageBox::No, this);
    box->setAttribute(Qt::WA_DeleteOnClose);
    // Labels and names come from the phone: never interpreted as rich text.
    box->setTextFormat(Qt::PlainText);
    box->setText("A link wants to open \"" + label + "\" (" + pkgId + ") on " + deviceName
                 + ". Open it?");
    box->setDefaultButton(QMessageBox::No);
    QCheckBox *remember = new QCheckBox("Do not ask again for this app", box);
    box->setCheckBox(remember);
    QPointer<MainWindow> self(this);
    connect(box, &QDialog::finished, this, [self, box, remember, deviceId, pkgId, label](int result) {
        if (self.isNull())
            return;
        self->confirmingLaunch = false;
        if (result != QMessageBox::Yes)
            return;
        if (remember->isChecked())
            self->config.setUrlLaunchApproved(deviceId, pkgId);
        // The device may have changed while the dialog was open: launchApp checks it again.
        self->launchApp(deviceId, pkgId, label);
        Q_UNUSED(box)
    });
    box->open();
}

bool MainWindow::confirmQuit(){
    int running = 0;
    const QList<Device*> devs = devicesManager->allDevices();
    for (Device *dev : devs)
        running += dev->runningScrcpyCount();
    if (running == 0)
        return true;

    QMessageBox box(QMessageBox::Question, "FUP", QString(), QMessageBox::NoButton, this);
    box.setText(QString("Hay %1 ventana(s) de scrcpy abiertas desde FUP.").arg(running));
    box.setInformativeText("¿Qué quieres hacer con ellas?");
    QPushButton *terminate = box.addButton("Terminar", QMessageBox::DestructiveRole);
    QPushButton *keep = box.addButton("Mantener", QMessageBox::AcceptRole);
    QPushButton *cancel = box.addButton("Cancelar", QMessageBox::RejectRole);
    box.setDefaultButton(cancel);
    box.setEscapeButton(cancel);
    box.exec();
    if (box.clickedButton() == terminate) {
        for (Device *dev : devs)
            dev->killScrcpy();
        return true;
    }
    if (box.clickedButton() == keep) {
        for (Device *dev : devs)
            dev->releaseScrcpy();
        return true;
    }
    return false;
}

void MainWindow::handleLaunchRequest(QString deviceId, QString pkgId){
    if (!Device::isValidPackageId(pkgId)) {
        qWarning() << "ignoring fup:// launch with invalid package id" << pkgId;
        return;
    }
    // Clear first: selecting the device re-enters launchersSetSlot, which retries the pending one.
    pendingLaunch = PendingLaunch();
    if (tryLaunch(deviceId, pkgId))
        return;
    // FUP may have just been started by the click: the phone pushes its launcher list a bit
    // later, so keep one request for a short while instead of failing at once.
    qWarning() << "fup:// launch not ready yet (unknown device or package):" << deviceId << pkgId;
    pendingLaunch.deviceId = deviceId;
    pendingLaunch.pkgId = pkgId;
    pendingLaunch.age.start();
}

void MainWindow::parceReceivedMessage(quint32 instanceId, QByteArray message){
    Q_UNUSED(instanceId)
    Application *application = qobject_cast<Application *>(QCoreApplication::instance());
    if (application == nullptr)
        return;
    // Same parser and rate limit as the macOS QFileOpenEvent path; invalid input is ignored.
    application->handleLaunchMessage(message);
}

void MainWindow::retryPendingLaunch(){
    if (pendingLaunch.deviceId.isEmpty())
        return;
    if (!pendingLaunch.age.isValid() || pendingLaunch.age.elapsed() > 20000) {
        qWarning() << "dropping expired fup:// launch" << pendingLaunch.pkgId;
        pendingLaunch = PendingLaunch();
        return;
    }
    const PendingLaunch request = pendingLaunch;
    // Clear first: tryLaunch must not be able to re-enter through the device combo box.
    pendingLaunch = PendingLaunch();
    if (!tryLaunch(request.deviceId, request.pkgId))
        pendingLaunch = request;  // keeps the original age, so it still expires
}

void MainWindow::showTrayInfo(const QString &text){
    tray->showMessage("FUP", text, QSystemTrayIcon::Information, 5000);
}

void MainWindow::createNativeLaunchers(){
    Device *device = currentDevice();
    if (device == nullptr || !nativeLaunchers)
        return;
    QList<NativeLauncherSpec> apps;
    foreach (LauncherInfo *info, device->launchers()) {
        if (!Device::isValidPackageId(info->pkgId))
            continue;
        NativeLauncherSpec spec;
        spec.pkgId = info->pkgId;
        spec.label = info->label;
        spec.iconPath = Defs::localIconsPath(device->id()) + info->pkgId;
        apps.append(spec);
    }
    if (apps.isEmpty()) {
        showTrayInfo("No hay aplicaciones del teléfono para crear lanzadores.");
        return;
    }
    const NativeLauncherResult r = nativeLaunchers->createLaunchers(device->id(), apps);
    showTrayInfo(QString("Lanzadores nativos creados: %1, con error: %2.%3")
                     .arg(r.succeeded).arg(r.failed)
                     .arg(r.errorText.isEmpty() ? QString() : " " + r.errorText));
}

void MainWindow::removeNativeLaunchers(){
    Device *device = currentDevice();
    if (device == nullptr || !nativeLaunchers)
        return;
    const NativeLauncherResult r = nativeLaunchers->removeLaunchers(device->id());
    showTrayInfo(QString("Lanzadores nativos eliminados: %1, con error: %2.")
                     .arg(r.succeeded).arg(r.failed));
}

void MainWindow::scrcpyFailedSlot(Device *device, QString pkgid, QString output){
    if (device == nullptr || device != currentDevice())
        return;
    if (pkgid == Defs::ActionAudio || pkgid == Defs::ActionCallAudio)
        return;
    // The scrcpy output can echo text from the phone: show it as plain text.
    QMessageBox box(QMessageBox::Critical, "Error", QString(), QMessageBox::Ok, this);
    box.setTextFormat(Qt::PlainText);
    box.setText("scrcpy could not start on " + device->id() +
                (output.isEmpty() ? QString() : ":\n\n" + output));
    box.exec();
}

void MainWindow::diconectDevice(QString id){
    unhookDevice(id);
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
    // Only the icon cache of the current device. Never the cache root.
    Device *device = currentDevice();
    if (device == nullptr || currentDeviceId.isEmpty())
        return;
    const QString iconsDir = QDir::cleanPath(Defs::localIconsPath(currentDeviceId));
    const QString root = QDir::cleanPath(Defs::localPath(QString()));
    if (!iconsDir.startsWith(root + "/") || !iconsDir.endsWith("/icons"))
        return;
    if (!QDir(iconsDir).removeRecursively())
        qWarning() << "could not remove the icon cache of the device";
    Defs::ensurePrivateDir(iconsDir);
    // The phone sends the launchers and their icons again.
    requestAction(Defs::KEY_GET_LAUNCHERS);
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

// ---------------------------------------------------------------------------------------------
// Notification popups, calls and pairing status
// ---------------------------------------------------------------------------------------------

void MainWindow::setupPopupUi()
{
    stack = new NotificationStack(&config, this);
    stack->setAnchorWindow(this);

    // Status strip under the device combo. The apps list moves one row down.
    statusStrip = new DeviceStatusWidget(ui->centralwidget);
    ui->gridLayout->removeWidget(ui->scrollArea);
    ui->gridLayout->addWidget(statusStrip, 1, 0, 1, 4);
    ui->gridLayout->addWidget(ui->scrollArea, 2, 0, 1, 4);
    statusStrip->setDevice(nullptr);

    // Tray rows: status rows (added per device), then the two popup items.
    QAction *firstExisting = trayMenu->actions().isEmpty() ? nullptr : trayMenu->actions().first();
    showNotificationsAction = new QAction(tr("Show notifications", "ui.show_notifications"), trayMenu);
    connect(showNotificationsAction, &QAction::triggered, this, [this]() { stack->showAll(); });
    pauseNotificationsAction = new QAction(tr("Pause notification popups", "ui.popups.pause"), trayMenu);
    pauseNotificationsAction->setCheckable(true);
    pauseNotificationsAction->setChecked(config.uiSetting("ui/popupsPaused", false).toBool());
    connect(pauseNotificationsAction, &QAction::toggled, this, &MainWindow::applyPauseState);
    callPermissionsAction = new QAction(tr("Call permissions...", "call.perm.menu"), trayMenu);
    connect(callPermissionsAction, &QAction::triggered, this,
            [this]() { showCallPermissionDialog(currentDevice()); });
    QAction *separator = new QAction(trayMenu);
    separator->setSeparator(true);
    trayMenu->insertAction(firstExisting, showNotificationsAction);
    trayMenu->insertAction(firstExisting, pauseNotificationsAction);
    trayMenu->insertAction(firstExisting, callPermissionsAction);
    trayMenu->insertAction(firstExisting, separator);
    applyPauseState(pauseNotificationsAction->isChecked());
}

void MainWindow::applyPauseState(bool paused)
{
    config.setUiSetting("ui/popupsPaused", paused);
    // Hint on the tray icon: no popups or tray messages while paused.
    tray->setToolTip(paused ? tr("Pause notification popups", "ui.popups.pause") : QString());
}

void MainWindow::hookDevice(Device *dev)
{
    if (dev->property("uiHooked").toBool())
        return;
    dev->setProperty("uiHooked", true);
    const QString id = dev->id();

    connect(dev, &Device::notificationPosted, this,
            [this, dev](const NotificationHelper::Entry &entry, bool) { stack->post(dev, entry); });
    connect(dev, &Device::notificationRemoved, stack, &NotificationStack::remove);

    auto *popup = new CallPopup(dev, &config, stack);
    callPopups.insert(id, popup);
    connect(dev, &QObject::destroyed, popup, &QObject::deleteLater);
    connect(popup, &CallPopup::permissionPromptRequested, this, [this, dev]() { showCallPermissionDialog(dev); });
    connect(popup, &CallPopup::missedCallExpired, this,
            [this, dev](const NotificationHelper::Entry &entry) { stack->post(dev, entry); });

    connect(dev, &Device::pairingChanged, this, [this, dev]() {
        updateTrayStatus(dev);
        maybePromptCallPermissions(dev);
    });
    connect(dev, &Device::helloReceived, this, [this, dev]() { maybePromptCallPermissions(dev); });
    updateTrayStatus(dev);
}

void MainWindow::unhookDevice(const QString &deviceId)
{
    Device *dev = devicesManager != nullptr ? devicesManager->get(deviceId) : nullptr;
    if (dev != nullptr)
        stack->clearDevice(dev);
    if (CallPopup *popup = callPopups.take(deviceId)) {
        popup->hide();
        popup->deleteLater();
    }
    if (QAction *action = trayStatusActions.take(deviceId)) {
        trayMenu->removeAction(action);
        action->deleteLater();
    }
    refreshCallPopupNames();
}

void MainWindow::updateTrayStatus(Device *dev)
{
    if (dev == nullptr)
        return;
    QAction *action = trayStatusActions.value(dev->id(), nullptr);
    if (action == nullptr) {
        action = new QAction(trayMenu);
        action->setEnabled(false);
        trayStatusActions.insert(dev->id(), action);
        trayMenu->insertAction(trayMenu->actions().first(), action);
    }
    action->setText(DeviceStatusWidget::trayLine(dev));
    action->setIcon(QIcon(DeviceStatusWidget::describe(dev).iconPath));
    if (dev->id() == currentDeviceId)
        refreshStatusStrip();
}

void MainWindow::refreshStatusStrip()
{
    if (statusStrip != nullptr)
        statusStrip->setDevice(currentDevice());
}

void MainWindow::refreshCallPopupNames()
{
    const bool several = callPopups.size() > 1;
    for (CallPopup *popup : qAsConst(callPopups))
        popup->setShowDeviceName(several);
}

void MainWindow::maybePromptCallPermissions(Device *dev)
{
    if (dev == nullptr || dev->pairingState() != Device::PairingState::Paired)
        return;
    if (!CallPermissionDialog::shouldPrompt(dev, &config))
        return;
    showCallPermissionDialog(dev);
}

void MainWindow::showCallPermissionDialog(Device *dev)
{
    if (dev == nullptr)
        return;
    auto *dialog = new CallPermissionDialog(dev, &config, this);
    QPointer<Device> guard(dev);
    connect(dialog, &CallPermissionDialog::granted, this, [guard]() {
        // Make the app reopen its connection so it reports its capabilities again.
        if (guard)
            guard->sendWake();
    });
    dialog->show();
    dialog->raise();
}
