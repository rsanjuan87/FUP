
#include "Defs.h"
#include "Defs.h"
#include "Device.h"

#include <QJsonDocument>
#include <QtCore/qjsonarray.h>
#include <QtCore/qjsonobject.h>
#include <QMap>
#include <QProcess>
#include <QSet>
#include <QGuiApplication>
#include <QScreen>
#include <QSvgRenderer>
#include <QPainter>
#include <QMessageBox>
#include <QPointer>

#ifdef Q_OS_WIN
    #include <windows.h>
#endif

Device::Device(QString line, Config *conf, QSystemTrayIcon *t, QObject *parent)
    : QObject{parent}
{

    while (line.contains("  ")) {
        line = line.replace("  ", " ");
    }
    line= line.trimmed();
    this->_line = line;
    this->config = conf;
    init();

    notifHelper = new NotificationHelper(id(), t, conf, remoteFupIconsDir());
}

void Device::init(){
    // adb.setProcessChannelMode(QProcess::MergedChannels);
    // connect(&adb, SIGNAL(finished(int)), this, SLOT(readAdb(int)));


    logcat.setProcessChannelMode(QProcess::MergedChannels);
    connect(&logcat, &QIODevice::readyRead, this, &Device::readLogcat);
    connect(&logcat, &QProcess::readyReadStandardError, this, &Device::readLogcat);
    connect(&logcat, &QProcess::readyReadStandardOutput, this, &Device::readLogcat);
    connect(&logcat, &QProcess::finished, this, [this]{
        if (!disconnecting)
            emit deviceDisconected(id());
    });

    if(appAdder == nullptr)
        appAdder = new AppAdder(config, id(), remoteFupDir()+"/launchers.json", this);
    connect(appAdder, &AppAdder::addLauncher, this, &Device::addedLauncherSlot);
    connect(appAdder, &AppAdder::launchersClearred, this, &Device::Cleared);
    connect(appAdder, &AppAdder::launchersSet, this, &Device::launchersSetSlot);

    connect(appAdder, &AppAdder::deviceDiconected, this, &Device::deviceDisconectedSlot);

    appAdder->start();
    screenSize();
    screenDpi();
}



Device::~Device(){
    if (appAdder != nullptr && appAdder->isRunning()) {
        appAdder->stop();
        appAdder->wait();
    }

    // adb.terminate();
    const QStringList keys = scrcpyProcess.keys();
    for(const QString &key: keys){
        QProcess * p = scrcpyProcess.take(key);
        if(p != nullptr){
            p->kill();
        }
    }
    logcat.terminate();
}

QString Device::id(){
    return _line.split(" ").first();
}

QString Device::status(){
    try{
        if (nulled()) {
            throw QException();
        }
        if(_line.contains("product")){
            return _line.split(" product:").first().split(" ")[1];
        }else{
            return _line.split(" transport_id:").first().split(" ").last();
        }
    }catch(QException e){
        qDebug() << e.what();
    }
    return "offline";
}

QString Device::product(){
    return _line.split(" product:").last().split(" model:").first();
}

QString Device::model(){
    if(_line.contains("model:")){
        return _line.split(" model:").last().split(" device:").first();
    }else{
        return id();
    }
}

QString Device::device(){
    return _line.split(" device:").last().split(" transport_id:").first();
}

QString Device::transportId(){
    return _line.split(" transport_id:").last();
}


QString Device::screenSize(QString screenId){
    // if(_screenSize.isEmpty()){
    QString _screenSize;
        QProcess p;
        p.setProcessChannelMode(QProcess::MergedChannels);
        QStringList params;
        params << "-s" << id() << "shell" << "wm" << "size" << "-d" << screenId;
        p.start(config->adbPath(), params);
        p.waitForFinished();
        QString out = QString(p.readAll()).remove("\r");
        QString line = out.trimmed();
        _screenSize = QString(line.split(": ").last().remove("\n"));
    // }
    return _screenSize;
}


QString Device::screenDpi(QString screenId){
    if (screenId == "0" && !_screenDpi.isEmpty())
        return _screenDpi;

    // if(_dpi.isEmpty()){
        QString _dpi;
        QProcess p;
        p.setProcessChannelMode(QProcess::MergedChannels);
        QStringList params;
        params << "-s" << id() << "shell" << "wm" << "density" << "-d" << screenId;
        p.start(config->adbPath(), params);
        p.waitForFinished();
        QString out = QString(p.readAll()).remove("\r");
        QStringList lines = out.trimmed().split("\n");
        for(QString line: lines){
            if(line.contains("Physical")){
                _dpi = QString(line.split(": ").last().remove("\n"));
                break;
            }
        }
        if(_dpi.isEmpty()){
            _dpi = QString(out.split(": ").last().remove("\n"));
        }
        bool validDpi = false;
        _dpi.toDouble(&validDpi);
        if (screenId == "0")
            _screenDpi = validDpi ? _dpi : QString();
    // }
    return _dpi;
}


QStringList Device::screens(){
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    QStringList params;
    params << "-s" << id() << "shell" << "dumpsys" << "display" << "|" << "grep" << "mDisplayId=";
    p.start(config->adbPath(), params);
    p.waitForFinished();
    QString out = QString(p.readAll()).remove("\r");
    if(out.contains("not found")){
        if (!disconnecting)
            emit deviceDisconected(id());
        // throw DeviceDisconectedException();
    }
    QSet<int> set;
    for(QString l : out.split("\n")){
        if(l.isEmpty())continue;
        set <<  l.remove("mDisplayId=").remove(" ").remove(":").toInt();
    }
    QList<int> list = set.values();
    std::sort(list.begin(), list.end());
    QStringList res;
    for(int e : list){
        res << QString().setNum(e);
    }

    return res;
}

QSet<LauncherInfo *> Device::launchers()
{
    if (this != nullptr && appAdder != nullptr) {
        return appAdder->launchers;
    } else {
        // Manejo cuando appAdder es nulo
        return QSet<LauncherInfo*>();
    }
}

QString Device::remoteFupDir(){
    if (_fupDir.isEmpty()){
        QProcess p;
        p.setProcessChannelMode(QProcess::MergedChannels);
        QStringList params;
        params << "-s" << id() << "shell" << "run-as org.santech.fup pwd";
        p.start(config->adbPath(), params);
        p.waitForFinished();
        QString out = QString(p.readAll()).remove("\r");
        out = out.trimmed()+"/files";
        _fupDir = out;
    }
    return _fupDir;
}

QString Device::remoteFupIconsDir(){
    return QString(remoteFupDir() + "/icons");
}

void Device::connectDevice(){

    if (this == nullptr || logcat.state() == QProcess::Running) {
        return;
    }
    disconnecting = false;
    _screenDpi.clear();

    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);

    // /////creating remote folders
    // QStringList params;
    // params << "-s" << id() << "shell mkdir -p " + Defs::remoteFupIconsDir() + " && chmod 777 -R " + Defs::remoteFupDir();
    // p.start(config->adbPath(), cmd.split(" "));
    // p.waitForFinished();
    // QString out = QString(p.readAll()).remove("\r");

    // //clean p readstream
    // QString(p.readAll()).remove("\r");

    //get remote date

    QStringList params;
    params << "-s" << id() << "reverse"
           << ("tcp:"+QString().setNum(Defs::serverPort))
           << ("tcp:"+QString().setNum(Defs::serverPort));
    p.start(config->adbPath(), params);
    p.waitForFinished();

    p.start(config->adbPath() , QString("-s "+ id() +" shell date +'%m-%d %H:%M:%S.000'").split(" "));
    p.waitForFinished();
    QString time = QString(p.readAll()).remove("\r").replace("\n", "");
    if (_screenDpi.isEmpty())
        screenDpi();
    //to connnect logcat with that date
    params.clear();
    // QString("-s "+ id() +" shell logcat -s "+ Defs::KEY_PACKAGE_ID + " -T '"+time+"'").split(" ")
    params << "-s" << id() << "logcat" << "-s" << Defs::KEY_PACKAGE_ID << "-T" << time;
    logcat.start(config->adbPath(), params);

    // runInAdb("monkey -p " + Defs::KEY_PACKAGE_ID + "  -c android.intent.category.LAUNCHER 1");

    requestAction(Defs::KEY_START_SERVICE);
    requestAction(Defs::KEY_GET_LAUNCHERS);
    runInAdb("pm grant " + Defs::KEY_PACKAGE_ID + " android.permission.POST_NOTIFICATIONS");
    //todo not asignable runInAdb("pm grant " + Defs::KEY_PACKAGE_ID + " android.permission.BIND_NOTIFICATION_LISTENER_SERVICE");
    runInAdb("monkey -p "+Defs::KEY_PACKAGE_ID+" -c android.intent.category.LAUNCHER 1", [this](QProcess* p){
        QString out = QString(p->readAll());
        if(out.contains("error"))
            runInAdb("am start -n "+Defs::KEY_PACKAGE_ID+"/.MainActivity");
    });
}

void Device::disconnectDevice(){
    if(nulled())
        return;
    disconnecting = true;
    logcat.terminate();
}

void Device::requestAction(QString action, std::function<void(QProcess*)> onAdbFinished){
    return requestAction(action, QMap<QString, QString>(), onAdbFinished);
}

void Device::requestAction(QString action, QMap<QString, QString> extras, std::function<void(QProcess*)> onAdbFinished) {
    QPointer<QProcess> p = new QProcess(this);
    p->setProcessChannelMode(QProcess::MergedChannels);
    QStringList params = QStringList()
                         << "-s" << id() <<"shell" << "am" << "broadcast" << "-a"
                         << "android.intent.action.VIEW" << "-n"
                         << Defs::KEY_PACKAGE_ID + "/" +
                                Defs::KEY_PACKAGE_ID + ".BroadcastReceiver"
                         << "--es" << "action" << "'" + action + "'"
                         << "--es" << "deviceId" << "'" + id() + "'";
    for (auto it = extras.constBegin(); it != extras.constEnd(); ++it) {
        params << "--es" << it.key() << it.value();
    }
    QObject::connect(p.data(), &QProcess::finished, this,
                     [this, p, onAdbFinished](int, QProcess::ExitStatus){
        QMetaObject::invokeMethod(this, [p, onAdbFinished]() {
            if (p.isNull())
                return;
            if(onAdbFinished != nullptr){
                onAdbFinished(p.data());
            }
            if (!p.isNull())
                p->deleteLater();
        }, Qt::QueuedConnection);
    });
    p->start(config->adbPath(), params);

}



void Device::getAppList(){
    runInAdb("pm list packages -3");
}

// void Device::readAdb(int){
//     QStringList out = QString(adb.readAll().remove("\r")).split('\n');
//     parse(out);
// }

void Device::readLogcat(){
    QStringList out = QString(QString(logcat.readAll()).remove("\r")).split('\n');
    parseMessages(out);
}

void Device::runInAdb(QString shell, std::function<void(QProcess*)> onAdbFinished){
    QStringList params;
    params << "-s" << id() << "shell" << shell;
    QPointer<QProcess> p = new QProcess(this);
    p->setProcessChannelMode(QProcess::MergedChannels);

    QObject::connect(p.data(), &QProcess::finished, this,
                     [this, p, onAdbFinished](int, QProcess::ExitStatus){
        QMetaObject::invokeMethod(this, [p, onAdbFinished]() {
            if (p.isNull())
                return;
            if(onAdbFinished != nullptr){
                onAdbFinished(p.data());
            }
            if (!p.isNull())
                p->deleteLater();
        }, Qt::QueuedConnection);
    });

    p->start(config->adbPath(), params);
    // adbList << p;
}





// void Device::runInAdb(QString shell, std::function<void(QProcess*)> onAdbFinished){
//     QStringList params;
//     params << "-s" << id() << "shell" << shell;
//     QProcess* p = new QProcess(0);
//     p->setProcessChannelMode(QProcess::MergedChannels);
//     // connect(p, SIGNAL(finished(int)), this,  SLOT([p &onAdbFinished](int exitCode) {
//         // onAdbFinished(p);
//     // }));
//     connect(p, SIGNAL(finished(int)), this, SLOT([this p &onAdbFinished](int exitCode){
//                 QMetaObject::invokeMethod(this, [p]() {
//                     onAdbFinished(p);
//                 }, Qt::QueuedConnection);
//             }));
//     p->startDetached(config->adbPath(), params);
//     adbList << p;
// }



void Device::parseMessages(QStringList out){
    //qDebug() << out;
    if(!out.isEmpty()){
        if(out.at(0).startsWith("---------"))
            out.removeAt(0);
        foreach(QString s, out){
            if(s.isEmpty())
                continue;
            int i = s.indexOf(Defs::KEY_PACKAGE_ID);
            QString data = s.mid(i+Defs::KEY_PACKAGE_ID.length()+2);
            if(data.startsWith(Defs::KEY_NOTIFICACTION_CHANNEL)){
                notifHelper->parse(data, id());
            } else if (data.startsWith(Defs::KEY_GET_PACKAGE_ICON)) {
                /*QProcess p;
                QString path = data.remove(Defs::KEY_GET_PACKAGE_ICON + ", ");
                p.start(config->adbPath(), QStringList()
                                                  << "-s" << id() << "shell"
                                                            << "cat" << path << " || "
                                                            << "echo"
                                                            << "''"
                                                            << ">" << path);
                p.waitForFinished();
                p.readAll();*/
            } else if (data.startsWith(Defs::KEY_SAVED_PACKAGE_ICON)) {
                // QString remotePath = data.remove(Defs::KEY_SAVED_PACKAGE_ICON + ", ");
                // getIcon(remotePath);
            }else if (data.startsWith(Defs::KEY_GET_LAUNCHERS)){
                // //getFile(Defs::KEY_LAUNCHERS_FILE);
                // QProcess p;
                // p.setTextModeEnabled(true);
                // p.setProcessChannelMode(QProcess::MergedChannels);
                // QStringList params;
                QString filePath = data.remove(Defs::KEY_GET_LAUNCHERS + ", ");
                loadApps(filePath);
            }else if (data.startsWith(Defs::KEY_APP_RESUMED)){
                QString pkgId = data.remove(Defs::KEY_APP_RESUMED + ", ");
                if (config->coherenceMode){
                    stopScrcpy(pkgId);
                    if (scrcpyProcess.count() <= 1)
                        stopScrcpy(Defs::ActionAudio);
                    emit appClosed(id(), pkgId);
                }
            }

        }

    }
}

void Device::loadApps(QString path){
    if(this != nullptr && appAdder != nullptr && appAdder->isRunning()){
        return;
    }
    appAdder->filePath = path;
    appAdder->kill.store(false);
    appAdder->start();
}


void Device::deviceDisconectedSlot(){
    if (!disconnecting)
        emit deviceDisconected(id());
}


void Device::addedLauncherSlot(LauncherInfo* info){
    emit addLauncher(info, id());
}


void Device::launchersSetSlot(QSet<LauncherInfo*> list){
    emit launchersSet(list, id());
}

void Device::Cleared(){
    emit launchersClearred(id());
}

// void Device::getIcon(QString remotePath){
//     QProcess p;
//     p.setProcessChannelMode(QProcess::MergedChannels);
//     QString localFolderIconPath = Defs::localIconsPath(id());
//     QDir().mkpath(localFolderIconPath);
//     QFileInfo remoteInfo(remotePath);
//     QStringList params;
//     params << "-s" << id() << "shell" << "run-as "+ Defs::KEY_PACKAGE_ID+" cat " + remotePath;
//     p.start(config->adbPath(),params);
//     p.waitForFinished();
//     QByteArray  out = QString(p.readAll()).remove("\r");

//     QFile file(localFolderIconPath + "/" + remoteInfo.fileName());
//     if (file.open(QIODevice::WriteOnly)) {
//         file.write(out);
//         file.close();
//     } else {
//         // Manejar error de apertura de archivo
//     }

// }




// void Device::parse(QStringList out){
//    /* if(!out.isEmpty()){
//         if(out.at(0) == Defs::KEY_GET_PACKAGES){
//             out.removeAt(0);
//             //updatePackages(out);
//             appAdder->setList(out);
//             appAdder->start();
//         }
//     }*/
// }

QProcess::ProcessState Device::scrcpyStatus(QString pkgId){
    if (scrcpyProcess.contains(pkgId)){
        return scrcpyProcess.value(pkgId)->state();
    }
    return QProcess::NotRunning;
}


void Device::stopScrcpy(QString pkgId){
    if(scrcpyProcess.contains(pkgId)){
        QProcess *p = scrcpyProcess.take(pkgId);
        if (p != nullptr){
            readScrcpyOutput(p, pkgId, true);
            if (p->state() != QProcess::NotRunning)
                p->kill();
            else
                p->deleteLater();
        }
    }
    if (pkgId != Defs::ActionAudio && config->coherenceMode &&
        scrcpyProcess.count() <= 1)
        stopScrcpy(Defs::ActionAudio);
}

QPixmap svgToPix(QString path){
    QSvgRenderer renderer(*new QString(path));
    QPixmap pixmap(renderer.defaultSize());
    QPainter* painter =new QPainter(&pixmap);
    renderer.render(painter);
    painter->end();
    return pixmap;
}

void Device::raiseWindow(QString pkgid, QString title){
    QProcess *scrcpy = scrcpyProcess.value(pkgid, nullptr);
    if (scrcpy == nullptr)
        return;
    return raiseWindow(title, scrcpy->processId());
}

void Device::raiseWindow(QString title, int pid){
#ifdef Q_OS_WIN
    // Obtener la ventana de la aplicación hija
    HWND hwndHijo = FindWindow(NULL, title);

    if (hwndHijo != NULL)
    {
        // Permitir que la ventana hija tome el foco
        if (!AllowSetForegroundWindow(hwndHijo))
        {
            // Manejo de error si AllowSetForegroundWindow falla
        }

        DWORD dwResult = 0;
        BOOL bSuccess = SendMessageTimeout(hwndHijo, WM_USER + 1, 0, 0, SMTO_NORMAL, 1000, &dwResult);
        bool ok = bSuccess && dwResult == 0;
        // Enviar el mensaje personalizado para activar la ventana
        if (!ok)
        {
            // Manejo de error si enviarMensajeAPrimeroPlano falla
        }
    }
#elif defined Q_OS_MAC
    QString scriptAppleScript = R"(
    tell application "System Events"
        if exists (processes where name is ")" + title + R"(") then
            tell process ")" + title + R"("
                set frontmost to true
            end tell
        end if
    end tell
)";

    QProcess procesoAppleScript;
    procesoAppleScript.startDetached("osascript", {"-e", scriptAppleScript});


    // QString scriptAppleScript = R"(
    //     tell application ")" + title + R"("
    //         activate
    //     end tell
    // )";

// QProcess procesoAppleScript;
// procesoAppleScript.startDetached("osascript", {"-e", scriptAppleScript});
#elif defined Q_OS_LINUX
    // Utilizar xdotool para activar la ventana
    QProcess activateWindowProcess;
    activateWindowProcess.startDetached("xdotool", QStringList()
                                               << "windowactivate"
                                               << "--sync"
                                               << QString().number(pid));
#else
    // ???
#endif
    // qDebug()<< "window " + title + " raise send pid:" + QString().setNum(pid);
}

QString Device::screenId(QString pkgId){
    QProcess *scrcpy = scrcpyProcess.value(pkgId, nullptr);
    if (scrcpy == nullptr)
        return QString();
    return scrcpy->property("screenId").toString();
}

QProcess *Device::scrcpyProcessFor(const QString &pkgId) const
{
    return scrcpyProcess.value(pkgId, nullptr);
}

void Device::readScrcpyOutput(QProcess *scrcpy, QString pkgId, bool flush){
    if (scrcpy == nullptr)
        return;

    QByteArray buffered = scrcpy->property("scrcpyOutput").toByteArray();
    buffered.append(scrcpy->readAll());
    if (flush && !buffered.endsWith('\n'))
        buffered.append('\n');
    const qsizetype lastLineEnd = buffered.lastIndexOf('\n');
    if (lastLineEnd < 0) {
        scrcpy->setProperty("scrcpyOutput", buffered);
        return;
    }

    const QByteArray completeOutput = buffered.left(lastLineEnd + 1);
    scrcpy->setProperty("scrcpyOutput", buffered.mid(lastLineEnd + 1));
    for (const QByteArray &rawLine : completeOutput.split('\n')) {
        const QString line = QString::fromUtf8(rawLine).remove("\r");
        if (line.isEmpty())
            continue;
        qDebug() << "dev: " + id() + " pkg: " + pkgId + " > " + line;

        if (pkgId == Defs::ActionMainScreen)
            continue;

        if (line.contains("Virtual display id is ")) {
            const QString virtualScreenId =
                line.split("Virtual display id is ").last().trimmed();
            if (!virtualScreenId.isEmpty() && virtualScreenId != "0") {
                _lastScreenId = virtualScreenId;
                scrcpy->setProperty("screenId", virtualScreenId);
                if (!_screenDpi.isEmpty()) {
                    const QString dpi =
                        QString::number(_screenDpi.toDouble() / 2);
                    runInAdb("wm density " + dpi + " -d " +
                             virtualScreenId);
                }
            }
        }
        if (line.contains("Texture: ")) {
            const QString size = line.split("Texture: ").last().trimmed();
            config->setScreenSize4Pkg(id(), size, pkgId);
        }
        if (line.contains("New size is ")) {
            const QString size = line.split("New size is ").last()
                                      .split(" ").first().trimmed();
            config->setScreenSize4Pkg(id(), size, pkgId);
        }
    }
}

void Device::runScrcpy(QString pkgId, QString title, QStringList params, QString screenSize){
    if(nulled()){
        return;
    }
    if(pkgId == Defs::ActionVirtualDesktop){
        QPixmap pixmap(":/computer");
        if (pixmap.save(Defs::localIconsPath(id())+"/"+pkgId, "png"))
            qDebug() << Defs::localIconsPath(id())+"/"+pkgId;
    }else if(pkgId == Defs::ActionMainScreen){
        QPixmap pixmap(":/phone");
        if (pixmap.save(Defs::localIconsPath(id())+"/"+pkgId, "png"))
            qDebug() << Defs::localIconsPath(id())+"/"+pkgId;
    }

    if(scrcpyProcess.contains(pkgId)){
        QProcess* scrcpy = scrcpyProcess.value(pkgId, nullptr);
        if(scrcpy != nullptr){
            if (scrcpy->state() == QProcess::NotRunning) {
                stopScrcpy(pkgId);
            }else{
                raiseWindow(title, scrcpy->processId());
                return;
            }
        }
    }

    if(title == ""){
        title = model();
    }
    if(pkgId == Defs::ActionVirtualDesktop){
        QSize s = QGuiApplication::primaryScreen()->size();
        screenSize =
            QString().setNum(s.width()) + "x" + QString().setNum(s.height());
    }
    if(screenSize ==""){
        screenSize = config->screenSize4Pkg(id(), pkgId);
    }
    if(screenSize ==""){
        screenSize = config->customScreenSize();
    }
    if(screenSize ==""){
        screenSize = this->screenSize();
    }
    QStringList args;
    args << "-s" << id() << "--no-cleanup";
    QProcess mklink;
    QFileInfo appLink(Defs::localPath(id())+"/apps/"+title);
    if(!appLink.dir().exists()){
        QDir().mkdir(appLink.dir().path());
    }
    mklink.setProcessChannelMode(QProcess::MergedChannels);
#ifdef Q_OS_WIN
    mklink.start("mklink", QStringList() << appLink.filePath() << config->scrcpyPath());
#else
    mklink.start("ln", QStringList() << "-s" << config->scrcpyPath() << appLink.filePath());
#endif
    mklink.waitForFinished();
    // QString out = mklink.readAll();

    QProcess* scrcpy = new QProcess(this);


    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    if (QFileInfo(config->adbPath()).isAbsolute()) {
        env.insert("PATH", env.value("PATH") + QDir::listSeparator() +
                               QFileInfo(config->adbPath()).dir().path());
    }

    env.insert("SCRCPY_ICON_PATH", Defs::localIconsPath(id()) + "/" + pkgId);
    if (config->coherenceMode) {
                              if (pkgId != Defs::ActionMainScreen &&
            pkgId != Defs::ActionAudio) {
            args << "--new-display=" + screenSize;
                              }
    }
    if (!config->scrcpyServerPath().isEmpty()) {
        env.insert("SCRCPY_SERVER_PATH", config->scrcpyServerPath());
    }

    scrcpy->setProcessChannelMode(QProcess::MergedChannels);
    QString screenId = "0";
    scrcpy->setProperty("screenId", screenId);
    scrcpy->setProperty("scrcpyOutput", QByteArray());
    scrcpyProcess.insert(pkgId, scrcpy);
    QPointer<QProcess> scrcpyGuard = scrcpy;
    connect(scrcpy, &QProcess::finished, this,
            [this, scrcpyGuard, pkgId](int, QProcess::ExitStatus){
        QMetaObject::invokeMethod(this, [this, scrcpyGuard, pkgId]() {
            if (scrcpyGuard.isNull())
                return;
            QProcess *scrcpy = scrcpyGuard.data();
            if (scrcpyProcess.value(pkgId, nullptr) != scrcpy) {
                scrcpy->deleteLater();
                return;
            }

            readScrcpyOutput(scrcpy, pkgId, true);
            scrcpyProcess.remove(pkgId);
            qDebug() << scrcpy->exitCode()<< scrcpy->exitStatus();
            if (pkgId != Defs::ActionAudio && config->coherenceMode &&
                scrcpyProcess.count() <= 1)
                stopScrcpy(Defs::ActionAudio);
            scrcpy->deleteLater();
            emit appClosed(id(), pkgId);
        }, Qt::QueuedConnection);
    });
    connect(scrcpy, &QProcess::errorOccurred, this,
            [this, scrcpyGuard, pkgId](QProcess::ProcessError) {
                if (scrcpyGuard.isNull())
                    return;
                QProcess *scrcpy = scrcpyGuard.data();
                if (scrcpyProcess.value(pkgId, nullptr) != scrcpy) {
                    scrcpy->deleteLater();
                    return;
                }
                if (scrcpy->state() != QProcess::NotRunning)
                    return;
                readScrcpyOutput(scrcpy, pkgId, true);
                scrcpyProcess.remove(pkgId);
                if (pkgId != Defs::ActionAudio && config->coherenceMode &&
                    scrcpyProcess.count() <= 1)
                    stopScrcpy(Defs::ActionAudio);
                scrcpy->deleteLater();
                emit appClosed(id(), pkgId);
            });

    connect(scrcpy, &QProcess::readyRead, this,
            [this, scrcpyGuard, pkgId]() {
        QMetaObject::invokeMethod(
            this,
            [pkgId, scrcpyGuard, this]() {
                if (scrcpyGuard.isNull())
                    return;
                QProcess *scrcpy = scrcpyGuard.data();
                if (scrcpyProcess.value(pkgId, nullptr) == scrcpy)
                    readScrcpyOutput(scrcpy, pkgId);
            },
            Qt::QueuedConnection);
    });


    if(pkgId != Defs::ActionAudio && config->coherenceMode){
        args << "--no-audio";
    }
    args << params;
    args << "--window-title="+title;
    QStringList l = env.toStringList();
    scrcpy->setProcessEnvironment(env);
    scrcpy->setWorkingDirectory(QFileInfo(config->scrcpyPath()).dir().absolutePath());
    scrcpy->start(appLink.absoluteFilePath(), args);
}

void Device::setLine(QString line) {
    _line = line;
    emit deviceUpdated(id());
}

bool Device::nulled(){
    return this == nullptr || config == nullptr;
}

QString Device::lastScreenId() {
    return _lastScreenId;
}

int Device::scrcpyCount() {
    return scrcpyProcess.count();
}

void Device::processLaunchers(const QString strJson)
{
    appAdder->processStrJson(strJson);
}

void Device::saveIcon(const QString fileName, const QByteArray body) {
    if(appAdder == nullptr)
        init();
    appAdder->saveIcon(fileName, body);
}

bool Device::checkIcon(const QString fileName, const int size) {
    if(appAdder == nullptr)
        init();
    return appAdder->checkIcon(fileName, size);
}

void Device::parseNotif(const QString body, QString deviceId)
{
    if(notifHere)
        notifHelper->parse(body, deviceId);
}

void Device::parseStatus(const QString body)
{
    QMap<QString, QString>  map = AppAdder::toJson(body);
    bool tf = map["notifStatus"] == "true";
    setAllowedNotif(tf);
}

void Device::requestNotificationsAccess()
{
    requestAction(Defs::KEY_GET_REQUEST_NOTIFICATIONS_ACCESS);
}

void Device::setAllowedNotif(bool tf) {
    allowAccessToNotif = tf;
    emit deviceUpdated(id());
}

bool Device::allowedAccessNotif() {
    return allowAccessToNotif;
}
