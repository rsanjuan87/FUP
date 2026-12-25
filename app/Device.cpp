#include "Defs.h"
#include "companion_apk.h"
#include "Device.h"
#include "wifi_pairing.h"
#include "popup_style.h"
#include "ws_command_server.h"
#include "virtual_display_watcher.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QtCore/qjsonarray.h>
#include <QtCore/qjsonobject.h>
#include <QMap>
#include <QProcess>
#include <QPainter>
#include <QImageReader>
#include <QSaveFile>
#include <QImage>
#include <QSet>
#include <QGuiApplication>
#include <QScreen>
#include <QPixmap>
#include <QPointer>
#include <QRegularExpression>
#include <QDateTime>
#include <QTimer>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QCoreApplication>

#ifdef Q_OS_WIN
    #include <windows.h>
#endif

namespace {
/// Longest wait for adb calls that run on the GUI thread.
constexpr int kBlockingAdbTimeoutMs = 4000;
/// Asynchronous adb calls are killed after this long so they cannot pile up.
constexpr int kAsyncAdbTimeoutMs = 30000;

/// File name of the per-app scrcpy symlink, which is also the macOS process name.
/// Titles come from the phone, so path separators and control characters are removed.
QString processNameFor(const QString &title)
{
    QString name = title;
    name.replace(QRegularExpression(QStringLiteral("[/\\\\:\\x00-\\x1f]")), "_");
    while (name.startsWith('.'))
        name.replace(0, 1, '_');
    if (name.isEmpty())
        name = QStringLiteral("app");
    return name;
}

/// Logs a program that cannot be started once per path, so a missing adb does not flood the log.
void reportStartFailure(const QString &program, const QString &detail)
{
    static QSet<QString> reported;
    if (reported.contains(program))
        return;
    reported.insert(program);
    qWarning() << "could not start" << program << ":" << detail;
}

/// Quotes a value for the Android shell (adb joins its arguments into one shell command).
QString shellQuote(const QString &value)
{
    QString quoted = value;
    quoted.replace("'", "'\\''");
    return "'" + quoted + "'";
}

struct BlockingResult {
    bool ok = false;
    int exitCode = -1;
    QString output;
};

/// Runs a short program on the calling thread, but never longer than timeoutMs.
BlockingResult runBlocking(const QString &program, const QStringList &args,
                           int timeoutMs = kBlockingAdbTimeoutMs)
{
    BlockingResult result;
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(program, args);
    if (!p.waitForStarted(timeoutMs)) {
        reportStartFailure(program, p.errorString());
        return result;
    }
    if (!p.waitForFinished(timeoutMs)) {
        qWarning() << program << args << "did not finish in" << timeoutMs << "ms, killing it";
        p.kill();
        p.waitForFinished(1000);
        return result;
    }
    result.ok = true;
    result.exitCode = p.exitCode();
    result.output = QString::fromUtf8(p.readAll()).remove("\r");
    return result;
}

/// Extracts the physical density from `wm density` output.
QString parseDensity(const QString &out)
{
    QString dpi;
    const QStringList lines = out.trimmed().split("\n");
    for (const QString &line : lines) {
        if (line.contains("Physical")) {
            dpi = line.split(": ").last().trimmed();
            break;
        }
    }
    if (dpi.isEmpty())
        dpi = out.split(": ").last().trimmed();
    bool valid = false;
    dpi.toDouble(&valid);
    return valid ? dpi : QString();
}
} // namespace

static bool isAudioKey(const QString &pkgId)
{
    return pkgId == Defs::ActionAudio || pkgId == Defs::ActionCallAudio;
}

Device::Device(QString line, Config *conf, QSystemTrayIcon *t, QObject *parent)
    : QObject{parent}
{

    while (line.contains("  ")) {
        line = line.replace("  ", " ");
    }
    line= line.trimmed();
    this->_line = line;
    this->config = conf;
    notifHelper = std::make_unique<NotificationHelper>(id(), t);
    connect(notifHelper.get(), &NotificationHelper::notificationPosted,
            this, &Device::notificationPosted);
    connect(notifHelper.get(), &NotificationHelper::notificationRemoved,
            this, &Device::notificationRemoved);
    notifHelper->setRouter([this](bool hasOtp, const QString &pkgId) { return notificationRoute(hasOtp, pkgId); });
    init();
}

void Device::init(){
    if (appAdder != nullptr)
        return;

    logcat.setProcessChannelMode(QProcess::MergedChannels);
    connect(&logcat, &QIODevice::readyRead, this, &Device::readLogcat);
    connect(&logcat, &QProcess::readyReadStandardError, this, &Device::readLogcat);
    connect(&logcat, &QProcess::readyReadStandardOutput, this, &Device::readLogcat);
    connect(&logcat, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this]{
        if (disconnecting)
            return;
        // The transport in use dropped but the phone is still listed another way (cable <-> adb
        // over Wi-Fi): continue there at once instead of waiting for the next poll.
        if (!_alternateSerials.isEmpty()) {
            const QString next = _alternateSerials.first();
            QTimer::singleShot(0, this, [this, next]() { switchTransport(next); });
            return;
        }
        // adb is gone but the Wi-Fi link keeps the phone: it stays listed and reachable.
        if (_wifiLinked && config != nullptr && config->wifiAutoLink()) {
            setAdbPresent(false);
            return;
        }
        emit deviceDisconected(id());
    });
    connect(&logcat, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error){
        if (error == QProcess::FailedToStart)
            reportStartFailure(config->adbPath(), logcat.errorString());
    });

    appAdder = new AppAdder(config, id(), QString(), this);
    connect(appAdder, &AppAdder::addLauncher, this, &Device::addedLauncherSlot);
    connect(appAdder, &AppAdder::launchersClearred, this, &Device::Cleared);
    connect(appAdder, &AppAdder::launchersSet, this, &Device::launchersSetSlot);

    connect(appAdder, &AppAdder::deviceDiconected, this, &Device::deviceDisconectedSlot);

    loadDpiAsync();
}

Device::~Device(){
    disconnecting = true;

    const QStringList keys = scrcpyProcess.keys();
    for(const QString &key: keys){
        QProcess * p = scrcpyProcess.take(key);
        if(p != nullptr){
            QObject::disconnect(p, nullptr, this, nullptr);
            p->kill();
            p->waitForFinished(1000);
            delete p;
        }
    }
    updateKeepAwake(true);
    QObject::disconnect(&logcat, nullptr, this, nullptr);
    if (logcat.state() != QProcess::NotRunning) {
        logcat.kill();
        logcat.waitForFinished(1000);
    }
}

QString Device::id() const {
    return _line.split(" ").first();
}

QString Device::adbSerial() const
{
    return _adbSerial.isEmpty() ? id() : _adbSerial;
}

void Device::setAdbSerial(const QString &serial)
{
    _adbSerial = serial == id() ? QString() : serial;
}

void Device::switchTransport(const QString &serial)
{
    if (serial == adbSerial())
        return;
    setAdbSerial(serial);
    if (nulled())
        return;
    // The old transport (cable, or a wireless connection) is gone or less preferred: logcat,
    // reverse rules and the pairing broadcast must go over the new one.
    if (logcat.state() != QProcess::NotRunning) {
        disconnecting = true;
        logcat.kill();
        logcat.waitForFinished(1000);
        disconnecting = false;
    }
    qInfo() << "device" << id() << "now uses adb transport" << serial;
    connectDevice();
}

QString Device::status(){
    if (nulled())
        return "offline";
    if(_line.contains("product")){
        const QStringList parts = _line.split(" product:").first().split(" ");
        if (parts.size() > 1)
            return parts.at(1);
    }else{
        const QString state = _line.split(" transport_id:").first().split(" ").last();
        if (state != id())
            return state;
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
    static const QRegularExpression digits(
        QRegularExpression::anchoredPattern(QStringLiteral("\\d+")));
    if (nulled() || !digits.match(screenId).hasMatch())
        return QString();
    const BlockingResult r = runBlocking(config->adbPath(), QStringList()
                                         << "-s" << adbSerial() << "shell" << "wm" << "size" << "-d" << screenId);
    if (!r.ok)
        return QString();
    // The value ends up in a scrcpy argument: only "<width>x<height>" is accepted.
    const QString size = QString(r.output.trimmed().split(": ").last().remove("\n"));
    return Defs::isValidScreenSize(size) ? size : QString();
}


QString Device::screenDpi(QString screenId){
    if (screenId == "0" && !_screenDpi.isEmpty())
        return _screenDpi;

    static const QRegularExpression digits(
        QRegularExpression::anchoredPattern(QStringLiteral("\\d+")));
    if (nulled() || !digits.match(screenId).hasMatch())
        return QString();
    const BlockingResult r = runBlocking(config->adbPath(), QStringList()
                                         << "-s" << adbSerial() << "shell" << "wm" << "density" << "-d" << screenId);
    if (!r.ok)
        return QString();
    const QString dpi = parseDensity(r.output);
    if (screenId == "0")
        _screenDpi = dpi;
    return dpi;
}

void Device::loadDpiAsync(){
    if (nulled())
        return;
    startAdb(QStringList() << "-s" << adbSerial() << "shell" << "wm" << "density" << "-d" << "0",
             [this](QProcess *p){
        const QString dpi = parseDensity(QString::fromUtf8(p->readAll()).remove("\r"));
        if (!dpi.isEmpty())
            _screenDpi = dpi;
    });
}

QSet<LauncherInfo *> Device::launchers()
{
    if (appAdder != nullptr)
        return appAdder->launchers;
    return QSet<LauncherInfo*>();
}

/// versionCode of the companion installed on the phone; 0 when it is not installed.
static int installedCompanionVersionCode(const QString &adb, const QString &serial, bool *queried)
{
    const BlockingResult info = runBlocking(adb, QStringList()
        << "-s" << serial << "shell" << "dumpsys" << "package" << Defs::KEY_PACKAGE_ID);
    *queried = info.ok && info.exitCode == 0;
    static const QRegularExpression pattern(QStringLiteral("versionCode=(\\d+)"));
    const QRegularExpressionMatch match = pattern.match(info.output);
    return match.hasMatch() ? match.captured(1).toInt() : 0;
}

/// Installs the companion app when the phone does not have it, and updates it when the shipped
/// APK has a higher versionCode (never downgrades, never uninstalls). Tried once per run and
/// device.
static void ensureCompanionInstalled(const QString &adb, const QString &serial)
{
    static QSet<QString> tried;
    if (tried.contains(serial))
        return;
    bool queried = false;
    const int installed = installedCompanionVersionCode(adb, serial, &queried);
    if (!queried)
        return;
    const CompanionApk::Info &package = CompanionApk::current();
    const int shipped = package.valid ? package.versionCode : 0;
    if (installed > 0 && (shipped == 0 || shipped <= installed))
        return;
    if (!package.valid) {
        tried.insert(serial);
        qWarning() << "companion app missing or outdated on" << serial << "and no valid fup.apk:"
                   << package.problem;
        return;
    }
    const QString apk = package.path;
    const BlockingResult r = runBlocking(adb, QStringList()
        << "-s" << serial << "install" << "-r" << apk, 120000);
    if (r.ok && r.output.contains("Success")) {
        qInfo() << "companion app" << (installed > 0 ? "updated" : "installed") << "on" << serial
                << "from versionCode" << installed << "to" << shipped;
        // Replacing the package can leave the notification listener unbound: rebind it so
        // notifications (and OTP codes) keep flowing without opening the app.
        const QString component = Defs::KEY_PACKAGE_ID + "/" + Defs::KEY_PACKAGE_ID + ".NotificationService";
        runBlocking(adb, QStringList() << "-s" << serial << "shell"
                    << "cmd notification disallow_listener " + component
                       + "; cmd notification allow_listener " + component);
    }
    else {
        tried.insert(serial); // a failed install is not retried until the next run
        qWarning() << "companion install failed on" << serial << r.output.trimmed()
                   << "(Xiaomi: enable 'Install via USB' in developer options)";
    }
}

void Device::connectDevice(){

    if (id().startsWith(QLatin1String("wifi-")))
        return;
    _adbPresent = true;
    if (nulled() || logcat.state() != QProcess::NotRunning) {
        return;
    }
    disconnecting = false;
    ensureCompanionInstalled(config->adbPath(), adbSerial());
    _screenDpi.clear();
    loadDpiAsync();
    // A previous run that ended without restoring the phone's screen timeout: do it now.
    _keepAwakeApplied = false;
    updateKeepAwake();

    QStringList params;
    // HTTP port, and the WebSocket command channel (contract v2) next to it.
    for (const int port : {Defs::serverPort, Defs::wsPort}) {
        params.clear();
        params << "-s" << adbSerial() << "reverse"
               << ("tcp:"+QString::number(port))
               << ("tcp:"+QString::number(port));
        runBlocking(config->adbPath(), params);
    }

    //get remote date to connect logcat from that moment
    const BlockingResult dateResult = runBlocking(config->adbPath(), QStringList()
        << "-s" << adbSerial() << "shell" << "date" << "+'%m-%d %H:%M:%S.000'");
    const QString time = dateResult.output.trimmed();
    static const QRegularExpression timePattern(QRegularExpression::anchoredPattern(
        QStringLiteral("\\d{2}-\\d{2} \\d{2}:\\d{2}:\\d{2}\\.\\d{3}")));

    params.clear();
    params << "-s" << adbSerial() << "logcat" << "-s" << Defs::KEY_PACKAGE_ID << "-T"
           << (timePattern.match(time).hasMatch() ? time : QStringLiteral("1"));
    logcat.start(config->adbPath(), params);

    grantCompanionPermissions();

    refreshIdentity();

    // The token is sent on every connect: it heals a reinstall or cleared app data.
    sendPair(true);
    sendWifiLocation();
    requestAction(Defs::KEY_START_SERVICE);
    requestAction(Defs::KEY_GET_LAUNCHERS);
    // The broadcasts above already start the companion's process (even after a force stop): its
    // screen is never opened, so the phone keeps showing whatever its user was doing.
    openWifiAdbPort();
}

/// Switches the phone's adb to TCP port 5555 (once per run and USB phone), so a later
/// `adb connect <phone>:5555` works without the cable or Wireless debugging pairing.
void Device::openWifiAdbPort()
{
    static QSet<QString> done;
    if (nulled() || adbSerial().contains(QLatin1Char(':')) || done.contains(id()) || !config->wifiAutoLink())
        return;
    done.insert(id());
    startAdb(QStringList() << "-s" << adbSerial() << "tcpip" << "5555", [](QProcess *) {});
}

/// Every permission the companion needs, in one adb call, before the phone is paired so the app
/// starts with them. Runs on every adb connect and every time the desktop opens, because a ROM
/// can revoke them. Failures are ignored (some ROMs refuse a grant); the call dialog covers the rest.
void Device::grantCompanionPermissions()
{
    if (nulled() || isRemote())
        return;
    const QString pkg = Defs::KEY_PACKAGE_ID;
    QStringList cmds;
    for (const char *perm : {"POST_NOTIFICATIONS", "READ_PHONE_STATE", "READ_CALL_LOG",
                             "READ_CONTACTS", "ANSWER_PHONE_CALLS",
                             "READ_EXTERNAL_STORAGE", "READ_MEDIA_IMAGES"})
        cmds << "pm grant " + pkg + " android.permission." + perm;
    cmds << "cmd notification allow_listener " + pkg + "/" + pkg + ".NotificationService";
    cmds << "cmd deviceidle whitelist +" + pkg;
    // Lets the companion open Android's package installer for updates delivered over Wi-Fi.
    cmds << "appops set " + pkg + " REQUEST_INSTALL_PACKAGES allow";
    // Lets the installer dialog (updates, files sent over Wi-Fi) open by itself from the background.
    cmds << "appops set " + pkg + " SYSTEM_ALERT_WINDOW allow";
    runBlocking(config->adbPath(), QStringList()
                << "-s" << adbSerial() << "shell" << cmds.join("; "));
}

void Device::resumeHelper()
{
    if (nulled() || isRemote())
        return;

    ensureCompanionInstalled(config->adbPath(), adbSerial());
    grantCompanionPermissions();

    // Recreate both adb reverse tunnels on every desktop open. This also repairs sessions
    // lost after adb reconnect or phone unlock while FUP stayed running.
    for (const int port : {Defs::serverPort, Defs::wsPort}) {
        runBlocking(config->adbPath(), QStringList()
            << "-s" << adbSerial() << "reverse"
            << (QStringLiteral("tcp:") + QString::number(port))
            << (QStringLiteral("tcp:") + QString::number(port)));
    }

    sendPair(true);
    requestAction(Defs::KEY_START_SERVICE);
    requestAction(Defs::KEY_GET_LAUNCHERS);
    // The broadcasts above already start the companion's process (even after a force stop): its
    // screen is never opened, so the phone keeps showing whatever its user was doing.
}

void Device::refreshIdentity()
{
    if (nulled() || isRemote())
        return;
    const QString script = QStringLiteral(
        "echo @name; settings get global device_name; "
        "echo @manufacturer; getprop ro.product.manufacturer; "
        "echo @brand; getprop ro.product.brand; "
        "echo @model; getprop ro.product.model; "
        "echo @market; getprop ro.product.marketname; "
        "echo @market2; getprop ro.product.vendor.marketname; "
        "echo @market3; getprop ro.config.marketing_name");
    const BlockingResult r = runBlocking(config->adbPath(), QStringList() << "-s" << adbSerial() << "shell" << script);
    if (!r.ok || r.exitCode != 0)
        return;
    const QSet<QString> known = {QStringLiteral("name"), QStringLiteral("manufacturer"),
                                 QStringLiteral("brand"), QStringLiteral("model"),
                                 QStringLiteral("market"), QStringLiteral("market2"),
                                 QStringLiteral("market3")};
    const QStringList lines = r.output.split(QRegularExpression(QStringLiteral("[\\r\\n]+")),
                                             Qt::SkipEmptyParts);
    QHash<QString, QString> values;
    QString key;
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.startsWith('@') && known.contains(line.mid(1))) {
            key = line.mid(1);
            continue;
        }
        if (!key.isEmpty() && !values.contains(key))
            values.insert(key, line);
    }
    auto clean = [](const QString &value) {
        const QString t = value.trimmed();
        return t.compare(QLatin1String("null"), Qt::CaseInsensitive) == 0 ? QString() : t;
    };
    const QString name = clean(values.value(QStringLiteral("name")));
    const QString manufacturer = clean(values.value(QStringLiteral("manufacturer")));
    const QString brand = clean(values.value(QStringLiteral("brand")));
    QString market = clean(values.value(QStringLiteral("market")));
    if (market.isEmpty())
        market = clean(values.value(QStringLiteral("market2")));
    if (market.isEmpty())
        market = clean(values.value(QStringLiteral("market3")));
    if (name == _deviceName && manufacturer == _manufacturer && brand == _brand
        && market == _marketName)
        return;
    _deviceName = name;
    _manufacturer = manufacturer;
    _brand = brand;
    _marketName = market;
    emit identityChanged();
}

void Device::setAdbPresent(bool present)
{
    if (_adbPresent == present)
        return;
    _adbPresent = present;
    emit deviceUpdated(id());
}

void Device::setRemoteIdentity(const QString &name, const QString &manufacturer)
{
    if (_deviceName == name && _manufacturer == manufacturer)
        return;
    _deviceName = name.left(64);
    _manufacturer = manufacturer.left(64);
    emit identityChanged();
}

void Device::ensureReverseRules(){
    constexpr qint64 kReverseCheckIntervalMs = 30000;
    if (nulled() || disconnecting || logcat.state() == QProcess::NotRunning)
        return;
    // Restoring the reverse rules is part of reconnecting on its own.
    if (!config->autoReconnect(id()))
        return;
    if (reverseCheckTimer.isValid() && reverseCheckTimer.elapsed() < kReverseCheckIntervalMs)
        return;
    reverseCheckTimer.restart();
    startAdb(QStringList() << "-s" << adbSerial() << "reverse" << "--list", [this](QProcess *p) {
        if (disconnecting)
            return;
        const QString out = QString::fromUtf8(p->readAll());
        if (out.contains(QStringLiteral("error:")))
            return;   // the phone is not reachable right now; the next check retries
        for (const int port : {Defs::serverPort, Defs::wsPort}) {
            const QString spec = "tcp:" + QString::number(port);
            if (out.contains(spec))
                continue;
            qWarning() << "adb reverse rule" << spec << "is missing on" << id() << ", restoring it";
            startAdb(QStringList() << "-s" << adbSerial() << "reverse" << spec << spec, nullptr);
        }
    });
}

void Device::disconnectDevice(){
    if(nulled())
        return;
    disconnecting = true;
    logcat.terminate();
}

void Device::startAdb(const QStringList &params, std::function<void(QProcess*)> onAdbFinished){
    if (isRemote())
        return;   // paired over Wi-Fi: there is no adb transport for this phone
    QPointer<QProcess> p = new QProcess(this);
    p->setProcessChannelMode(QProcess::MergedChannels);

    QObject::connect(p.data(), QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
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
    // A process that never started emits no finished(): report it and release the object.
    QObject::connect(p.data(), &QProcess::errorOccurred, this,
                     [this, p](QProcess::ProcessError error){
        if (p.isNull() || error != QProcess::FailedToStart)
            return;
        reportStartFailure(config->adbPath(), p->errorString());
        p->deleteLater();
    });
    // The context object is p, so the timer dies with the process.
    QTimer::singleShot(kAsyncAdbTimeoutMs, p.data(), [p]() {
        if (!p.isNull() && p->state() != QProcess::NotRunning) {
            // The arguments are not logged: a pairing broadcast carries the token.
            qWarning() << "adb call timed out, killing it";
            p->kill();
        }
    });

    p->start(config->adbPath(), params);
}

void Device::requestAction(QString action, std::function<void(QProcess*)> onAdbFinished){
    return requestAction(action, QMap<QString, QString>(), onAdbFinished);
}

void Device::requestAction(QString action, QMap<QString, QString> extras, std::function<void(QProcess*)> onAdbFinished) {
    requestAction(action, extras, QMap<QString, int>(), onAdbFinished);
}

void Device::requestAction(QString action, QMap<QString, QString> extras, QMap<QString, int> intExtras,
                           std::function<void(QProcess*)> onAdbFinished) {
    // Everything after "shell" is joined into one command line on the phone, so values are quoted
    // and keys (always constants) must be plain identifiers.
    static const QRegularExpression keyPattern(QStringLiteral("^[A-Za-z_][A-Za-z0-9_.]*$"));
    QStringList params = QStringList()
                         << "-s" << adbSerial() <<"shell" << "am" << "broadcast" << "-a"
                         << "android.intent.action.VIEW" << "-n"
                         << Defs::KEY_PACKAGE_ID + "/" +
                                Defs::KEY_PACKAGE_ID + ".BroadcastReceiver"
                         << "--es" << "action" << shellQuote(action)
                         << "--es" << "deviceId" << shellQuote(id());
    for (auto it = extras.constBegin(); it != extras.constEnd(); ++it) {
        if (!keyPattern.match(it.key()).hasMatch()) {
            qWarning() << "ignoring broadcast extra with invalid key" << it.key();
            continue;
        }
        params << "--es" << it.key() << shellQuote(it.value());
    }
    for (auto it = intExtras.constBegin(); it != intExtras.constEnd(); ++it) {
        if (!keyPattern.match(it.key()).hasMatch()) {
            qWarning() << "ignoring broadcast extra with invalid key" << it.key();
            continue;
        }
        params << "--ei" << it.key() << QString::number(it.value());
    }
    startAdb(params, onAdbFinished);
}

void Device::readLogcat(){
    QStringList out = QString(QString(logcat.readAll()).remove("\r")).split('\n');
    parseMessages(out);
}

void Device::runInAdb(QString shell, std::function<void(QProcess*)> onAdbFinished){
    startAdb(QStringList() << "-s" << adbSerial() << "shell" << shell, onAdbFinished);
}

void Device::parseMessages(QStringList out){
    // Nothing is trusted from logcat: any app on the phone can write a line with our tag.
    // Notifications and app-closed events only arrive through the authenticated channels.
    Q_UNUSED(out)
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

QProcess::ProcessState Device::scrcpyStatus(QString pkgId){
    if (scrcpyProcess.contains(pkgId)){
        return scrcpyProcess.value(pkgId)->state();
    }
    return QProcess::NotRunning;
}


int Device::shownWindowCount() const
{
    int n = 0;
    for (auto it = scrcpyProcess.constBegin(); it != scrcpyProcess.constEnd(); ++it)
        if (!isAudioKey(it.key()))
            ++n;
    return n;
}

namespace {
const QRegularExpression &settingInt()
{
    static const QRegularExpression re(QRegularExpression::anchoredPattern(QStringLiteral("-?\\d{1,10}")));
    return re;
}
const char *const kAwakeTimeoutKey = "awakeRestoreTimeout";
const char *const kAwakeStayOnKey = "awakeRestoreStayOn";
} // namespace

void Device::updateKeepAwake(bool blocking)
{
    if (nulled() || isRemote() || id().startsWith(QLatin1String("wifi-")))
        return;
    const bool want = shownWindowCount() > 0 && config->deviceSetting(id(), "keepAwake", true).toBool();
    if (want) {
        if (_keepAwakeApplied)
            return;
        _keepAwakeApplied = true;
        // Reads the phone's own values first (kept to restore them), then raises them.
        const QString script = QStringLiteral(
            "t=$(settings get system screen_off_timeout); s=$(settings get global stay_on_while_plugged_in); "
            "echo FUPAWAKE $t $s; settings put system screen_off_timeout 2147483647; "
            "settings put global stay_on_while_plugged_in 7");
        startAdb(QStringList() << "-s" << adbSerial() << "shell" << script, [this](QProcess *p) {
            const QStringList lines = QString::fromUtf8(p->readAll()).split(QLatin1Char('\n'));
            for (const QString &line : lines) {
                const QStringList parts = line.simplified().split(QLatin1Char(' '));
                if (parts.size() == 3 && parts.at(0) == QLatin1String("FUPAWAKE")
                        && settingInt().match(parts.at(1)).hasMatch() && settingInt().match(parts.at(2)).hasMatch()
                        && !config->deviceSetting(id(), kAwakeTimeoutKey).isValid()
                        && parts.at(1) != QLatin1String("2147483647")) {
                    // An earlier run that did not restore keeps its saved values: they are the phone's own.
                    config->setDeviceSetting(id(), kAwakeTimeoutKey, parts.at(1));
                    config->setDeviceSetting(id(), kAwakeStayOnKey, parts.at(2));
                }
            }
            // The last window closed while the values were still being read: restore now.
            if (shownWindowCount() == 0)
                updateKeepAwake(false);
        });
        return;
    }
    const QString timeout = config->deviceSetting(id(), kAwakeTimeoutKey).toString();
    const QString stayOn = config->deviceSetting(id(), kAwakeStayOnKey).toString();
    _keepAwakeApplied = false;
    if (!settingInt().match(timeout).hasMatch() || !settingInt().match(stayOn).hasMatch())
        return;
    config->setDeviceSetting(id(), kAwakeTimeoutKey, QVariant());
    config->setDeviceSetting(id(), kAwakeStayOnKey, QVariant());
    const QString script = QStringLiteral("settings put system screen_off_timeout %1; "
                                          "settings put global stay_on_while_plugged_in %2").arg(timeout, stayOn);
    const QStringList args = QStringList() << "-s" << adbSerial() << "shell" << script;
    if (blocking)
        runBlocking(config->adbPath(), args);
    else
        startAdb(args, nullptr);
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
        updateKeepAwake();
    }
    if (!isAudioKey(pkgId) && config->coherenceEnabled(id()) &&
        scrcpyProcess.count() <= 1)
        stopScrcpy(Defs::ActionAudio);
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
    HWND hwndHijo = FindWindowW(NULL, reinterpret_cast<LPCWSTR>(title.utf16()));

    if (hwndHijo != NULL)
    {
        // Permitir que la ventana hija tome el foco
        DWORD windowPid = 0;
        GetWindowThreadProcessId(hwndHijo, &windowPid);
        AllowSetForegroundWindow(windowPid);

        // Enviar el mensaje personalizado para activar la ventana
        DWORD dwResult = 0;
        SendMessageTimeout(hwndHijo, WM_USER + 1, 0, 0, SMTO_NORMAL, 1000, &dwResult);
    }
#elif defined Q_OS_MAC
    // The title comes from the phone: escape it so it stays a plain AppleScript string.
    QString safeTitle = processNameFor(title);
    safeTitle.replace("\\", "\\\\").replace("\"", "\\\"");
    safeTitle.replace(QRegularExpression(QStringLiteral("[\\x00-\\x1f]")), " ");
    QString scriptAppleScript = R"(
    tell application "System Events"
        if exists (processes where name is ")" + safeTitle + R"(") then
            tell process ")" + safeTitle + R"("
                set frontmost to true
            end tell
        end if
    end tell
)";

    QProcess procesoAppleScript;
    procesoAppleScript.startDetached("osascript", {"-e", scriptAppleScript});
#elif defined Q_OS_LINUX
    // Utilizar xdotool para activar la ventana
    QProcess activateWindowProcess;
    activateWindowProcess.startDetached("xdotool", QStringList()
                                               << "windowactivate"
                                               << "--sync"
                                               << QString().number(pid));
#else
    Q_UNUSED(title)
    Q_UNUSED(pid)
#endif
}

QProcess *Device::scrcpyProcessFor(const QString &pkgId) const
{
    return scrcpyProcess.value(pkgId, nullptr);
}

int Device::runningScrcpyCount() const
{
    int n = 0;
    for (QProcess *p : scrcpyProcess)
        if (p != nullptr && p->state() != QProcess::NotRunning)
            ++n;
    return n;
}

void Device::killScrcpy()
{
    const QStringList keys = scrcpyProcess.keys();
    for (const QString &key : keys) {
        QProcess *p = scrcpyProcess.take(key);
        if (p == nullptr)
            continue;
        QObject::disconnect(p, nullptr, this, nullptr);
        p->kill();
        p->waitForFinished(1000);
        delete p;
    }
    updateKeepAwake(true);
}

void Device::releaseScrcpy()
{
    const QStringList keys = scrcpyProcess.keys();
    for (const QString &key : keys) {
        QProcess *p = scrcpyProcess.take(key);
        if (p == nullptr)
            continue;
        QObject::disconnect(p, nullptr, this, nullptr);
        // Never deleted: the QProcess destructor would kill the window. FUP exits right after.
        p->setParent(nullptr);
    }
    // FUP exits: the phone gets its own screen timeout back (nothing would restore it later).
    updateKeepAwake(true);
}

// A per-app window closes by itself when the app leaves its virtual display. The display id comes
// from the scrcpy log line "New display: WxH/dpi (id=N)", validated as digits only.
void Device::startExitWatcher(QProcess *scrcpy, const QString &pkgId, const QString &line){
    if (!config->coherenceEnabled(id()) || !isValidPackageId(pkgId) || isAudioKey(pkgId))
        return;
    if (scrcpy->state() != QProcess::Running || scrcpyProcess.value(pkgId, nullptr) != scrcpy)
        return;
    if (scrcpy->property("vdWatcherStarted").toBool())
        return;
    const int displayId = VirtualDisplayTaskParser::displayIdFromScrcpyLine(line);
    if (displayId <= 0)
        return;
    scrcpy->setProperty("vdWatcherStarted", true);
    scrcpy->setProperty("vdDisplayId", displayId);
    emit virtualDisplayReady(pkgId, displayId);
    VirtualDisplayWatcher *watcher =
        new VirtualDisplayWatcher(config->adbPath(), adbSerial(), pkgId, displayId, scrcpy);
    QPointer<QProcess> guard = scrcpy;
    connect(watcher, &VirtualDisplayWatcher::appExited, this, [this, guard, pkgId](){
        if (guard.isNull() || scrcpyProcess.value(pkgId, nullptr) != guard.data())
            return;
        stopScrcpy(pkgId);
        emit appClosed(id(), pkgId);
    });
    watcher->start();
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

        // Keep the last lines so a startup failure can be shown to the user.
        QStringList tail = scrcpy->property("scrcpyTail").toStringList();
        tail << line;
        while (tail.size() > 8)
            tail.removeFirst();
        scrcpy->setProperty("scrcpyTail", tail);

        if (pkgId == Defs::ActionMainScreen)
            continue;

        if (pkgId == Defs::ActionVirtualDesktop)
            startDesktopShell(scrcpy, line);
        startExitWatcher(scrcpy, pkgId, line);

        // The output is text from a process we do not control (it can echo phone data):
        // only a plain "<width>x<height>" is stored, because it is reused as an argument.
        if (line.contains("Texture: ")) {
            const QString size = line.split("Texture: ").last().trimmed();
            if (Defs::isValidScreenSize(size))
                config->setScreenSize4Pkg(id(), size, pkgId);
        }
        if (line.contains("New size is ")) {
            const QString size = line.split("New size is ").last()
                                      .split(" ").first().trimmed();
            if (Defs::isValidScreenSize(size))
                config->setScreenSize4Pkg(id(), size, pkgId);
        }
    }
}

#ifdef Q_OS_UNIX
#include <signal.h>
/// scrcpy windows may outlive FUP ("keep" on quit). Their output pipe closes then, so SIGPIPE is
/// ignored in the child (an ignored signal stays ignored across exec) and logging cannot kill it.
class ScrcpyProcess : public QProcess
{
public:
    using QProcess::QProcess;
protected:
    void setupChildProcess() override { ::signal(SIGPIPE, SIG_IGN); }
};
#else
using ScrcpyProcess = QProcess;
#endif

#ifdef Q_OS_MAC
/// Builds (or refreshes) <appsDir>/<name>.app with a copy of scrcpy and the icon; returns the
/// executable path, or an empty string when the bundle could not be prepared.
static QString macMirrorExecutable(const QString &scrcpy, const QString &appsDir,
                                   const QString &name, const QString &title,
                                   const QString &iconPng)
{
    const QString bundle = appsDir + "/" + name + ".app";
    const QString macos = bundle + "/Contents/MacOS";
    const QString res = bundle + "/Contents/Resources";
    const QString exe = macos + "/" + name;
    if (!QDir().mkpath(macos) || !QDir().mkpath(res))
        return QString();
    const QFileInfo src(scrcpy);
    if (!src.exists())
        return QString();
    if (!QFileInfo::exists(exe) || QFileInfo(exe).size() != src.size()) {
        QFile::remove(exe);
        if (!QFile::copy(src.absoluteFilePath(), exe))
            return QString();
        QFile::setPermissions(exe, QFile::permissions(exe) | QFile::ExeOwner);
    }
    QString plistName = title.toHtmlEscaped();
    QFile plist(bundle + "/Contents/Info.plist");
    if (plist.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        plist.write(QStringLiteral(
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
            "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
            "<plist version=\"1.0\"><dict>\n"
            "<key>CFBundleName</key><string>%1</string>\n"
            "<key>CFBundleDisplayName</key><string>%1</string>\n"
            "<key>CFBundleExecutable</key><string>%2</string>\n"
            "<key>CFBundleIdentifier</key><string>org.santech.fup.mirror.%3</string>\n"
            "<key>CFBundleIconFile</key><string>icon</string>\n"
            "<key>CFBundlePackageType</key><string>APPL</string>\n"
            "</dict></plist>\n").arg(plistName, name.toHtmlEscaped(),
                QString(name).replace(QRegularExpression("[^A-Za-z0-9.-]"), "-")).toUtf8());
        plist.close();
    }
    const QString icns = res + "/icon.icns";
    if (QFileInfo::exists(iconPng)
        && (!QFileInfo::exists(icns)
            || QFileInfo(icns).lastModified() < QFileInfo(iconPng).lastModified())) {
        runBlocking("/usr/bin/sips", QStringList()
                    << "-s" << "format" << "icns" << iconPng << "--out" << icns, 5000);
    }
    // Bundle metadata changed: let LaunchServices notice it.
    QFile::setPermissions(bundle, QFile::permissions(bundle));
    QProcess::execute("/usr/bin/touch", QStringList() << bundle);
    return exe;
}
#endif

// Window and Dock icons are drawn into a square: a wider or taller PNG would be stretched.
// Pads the image to a centered transparent square (aspect ratio kept). No-op when it is square.
static void ensureSquareIcon(const QString &pngPath) {
    QImageReader reader(pngPath);
    const QSize size = reader.size();
    if (!size.isValid() || size.width() == size.height())
        return;
    QImage src(pngPath);
    if (src.isNull())
        return;
    const int side = qMax(src.width(), src.height());
    QImage square(side, side, QImage::Format_ARGB32);
    square.fill(Qt::transparent);
    QPainter painter(&square);
    painter.drawImage((side - src.width()) / 2, (side - src.height()) / 2, src);
    painter.end();
    square.save(pngPath, "PNG");
}

// True when this scrcpy build understands "--new-display=WxH/dpi:r" (the user's fork). Cached.
static bool scrcpyHasResizableDisplay(const QString &exe) {
    static QHash<QString, bool> cache;
    auto it = cache.constFind(exe);
    if (it != cache.constEnd())
        return it.value();
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(exe, QStringList() << "--help");
    bool ok = false;
    if (p.waitForFinished(5000))
        ok = p.readAll().contains(":r[<factor>]");
    cache.insert(exe, ok);
    return ok;
}

bool Device::saveWallpaper(const QByteArray &body, bool *changed)
{
    if (changed != nullptr)
        *changed = false;
    if (body.isEmpty() || body.size() > 1024 * 1024)
        return false;
    if (QImage::fromData(body).isNull())
        return false;
    const QString path = Defs::localWallpaperPath(id());
    if (QFileInfo::exists(path)) {
        QFile current(path);
        if (current.open(QIODevice::ReadOnly) && current.readAll() == body)
            return true;
    }
    if (!Defs::ensurePrivateDir(Defs::localPath(id())))
        return false;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(body) != body.size() || !file.commit())
        return false;
    if (changed != nullptr)
        *changed = true;
    emit wallpaperChanged();
    return true;
}

void Device::runScrcpy(QString pkgId, QString title, QStringList params, QString screenSize){
    if(nulled()){
        return;
    }
    if(pkgId == Defs::ActionVirtualDesktop){
        Defs::ensurePrivateDir(Defs::localIconsPath(id()));
        QPixmap pixmap(":/computer");
        if (pixmap.save(Defs::localIconsPath(id())+"/"+pkgId, "png"))
            qDebug() << Defs::localIconsPath(id())+"/"+pkgId;
    }else if(pkgId == Defs::ActionMainScreen){
        Defs::ensurePrivateDir(Defs::localIconsPath(id()));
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
    // Every candidate is checked before it becomes a scrcpy argument.
    if(!Defs::isValidScreenSize(screenSize)){
        screenSize = config->screenSize4Pkg(id(), pkgId);
    }
    if(!Defs::isValidScreenSize(screenSize)){
        screenSize = config->customScreenSize();
    }
    if(!Defs::isValidScreenSize(screenSize)){
        // Phone encoders cap the video near 1920x1088 and a portrait display is cut to 1088 tall,
        // so windows opened at the phone's size stay small. A landscape display fits the cap.
        screenSize = (pkgId == Defs::ActionMainScreen || isAudioKey(pkgId))
                         ? this->screenSize()
                         : (config->renderMode(id()) == "force" ? QStringLiteral("2560x1440")
                                                            : QStringLiteral("1920x1080"));
    }
    if(!Defs::isValidScreenSize(screenSize)){
        qWarning() << "no valid screen size for" << id() << pkgId;
        return;
    }
    QStringList args;
    args << "-s" << adbSerial() << "--no-cleanup";
    // Per-device settings; a device without its own key gets the global value.
    const QString codec = config->videoCodec(id());
    if (codec != "h264")
        args << "--video-codec=" + codec;

    // Phone mirror: phone icon. Virtual desktop: desktop icon. Otherwise the app's own icon.
    QString iconPath;
    {
        const QString iconsDir = Defs::localIconsPath(id());
        iconPath = iconsDir + "/" + pkgId;
        const QString res = pkgId == Defs::ActionMainScreen ? QStringLiteral(":/phone")
                          : pkgId == Defs::ActionVirtualDesktop ? QStringLiteral(":/computer")
                          : QString();
        if (!res.isEmpty()) {
            QDir().mkpath(iconsDir);
            if (!QFileInfo::exists(iconPath))
                QFile::copy(res, iconPath);
            ensureSquareIcon(iconPath);
        }
    }

    // On Unix scrcpy runs through a per-app symlink so every window is a process with its own
    // name. The title comes from the phone, so it is reduced to a safe file name first.
    QString scrcpyExe = config->scrcpyPath();
#ifndef Q_OS_WIN
    const QString linkName = processNameFor(title);
    const QString appsDir = Defs::localPath(id()) + "/apps";
    Defs::ensurePrivateDir(appsDir);
    const QString appLinkPath = appsDir + "/" + linkName;
    const BlockingResult mklink = runBlocking("ln", QStringList()
                                              << "-sfn" << config->scrcpyPath() << appLinkPath);
    if (mklink.ok && mklink.exitCode == 0 && QFileInfo(appLinkPath).exists())
        scrcpyExe = QFileInfo(appLinkPath).absoluteFilePath();
#ifdef Q_OS_MAC
    // The Dock takes the icon and name from the .app that holds the running executable, so each
    // mirror window runs a copy of scrcpy inside a small bundle with the app's icon.
    {
        const QString exe = macMirrorExecutable(config->scrcpyPath(), appsDir, linkName, title,
                                                iconPath);
        if (!exe.isEmpty())
            scrcpyExe = exe;
    }
#endif
#endif

    QProcess* scrcpy = new ScrcpyProcess(this);
    scrcpy->setProperty("startedMs", QDateTime::currentMSecsSinceEpoch());
    scrcpy->setProperty("scrcpyTail", QStringList());


    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    if (QFileInfo(config->adbPath()).isAbsolute()) {
        env.insert("PATH", env.value("PATH") + QDir::listSeparator() +
                               QFileInfo(config->adbPath()).dir().path());
    }

    // Official scrcpy reads scrcpy.png from the SCRCPY_ICON_DIR directory (it replaces the Dock icon
    // at startup), so each window gets its own directory holding its icon.
    if (QFileInfo::exists(iconPath)) {
        const QString iconDir = Defs::localPath(id()) + "/apps/" + processNameFor(title) + ".icon";
        QDir().mkpath(iconDir);
        const QString target = iconDir + "/scrcpy.png";
        if (!QFileInfo::exists(target)
            || QFileInfo(target).lastModified() < QFileInfo(iconPath).lastModified()) {
            QFile::remove(target);
            QFile::copy(iconPath, target);
        }
        env.insert("SCRCPY_ICON_DIR", iconDir);
    }
    if (config->coherenceEnabled(id()) &&
        pkgId != Defs::ActionMainScreen && !isAudioKey(pkgId)) {
        // One virtual display per window. The density is halved, as before, so the app
        // gets room like on a desktop. When the id is a package, scrcpy starts it there
        // (force-stopping it first) and -x keeps the display sized to the window.
        QString newDisplay = "--new-display=" + screenSize;
        bool dpiOk = false;
        const int dpi = screenDpi().toInt(&dpiOk);
        // A density set for this device (per app window or virtual desktop) wins over the
        // phone's own density.
        const int customDpi = config->displayDpi(
            id(), pkgId == Defs::ActionVirtualDesktop ? QStringLiteral("desktop")
                                                      : QStringLiteral("default"));
        // ...and a density set for this very app wins over both.
        const int appDpi = isValidPackageId(pkgId) ? config->displayDpi(id(), QStringLiteral("app.") + pkgId) : 0;
        if (appDpi > 0)
            newDisplay += "/" + QString::number(appDpi);
        else if (customDpi > 0)
            newDisplay += "/" + QString::number(customDpi);
        else if (dpiOk && dpi > 0)
            newDisplay += "/" + QString::number(dpi / 2);
        // The fork (3.3.3 + resizable-virtual-display) resizes the display with ":r"; the
        // official scrcpy needs -x and --render-fit instead.
        const bool resizableFork = scrcpyHasResizableDisplay(config->scrcpyPath());
        if (resizableFork)
            newDisplay += ":r";
        args << newDisplay;
        const bool isDesktop = pkgId == Defs::ActionVirtualDesktop;
        if (isValidPackageId(pkgId) || isDesktop) {
            // A per-app window shows only the app: no status bar, no navigation bar. Back
            // stays available with right click or MOD+b in the scrcpy window. The desktop
            // window starts no app: FUP Desktop (the shell) is started on it later and draws
            // its own bars, with the same flex-resize flags as the app windows.
            // With the phone's own desktop on the display the system draws its own bars and
            // window frames: scrcpy must not hide them. Only per-app windows and FUP's shell
            // run without system decorations.
            if (!isDesktop || useFupDesktopShell())
                args << "--no-vd-system-decorations";
            if (!isDesktop)
                args << "--start-app=+" + pkgId;
            if (!resizableFork && config->flexDisplay(id())) {
                // -x alone renders unscaled. With the "scale to window" setting on, letterbox
                // stretches the picture to the window when the encoder caps the video below it.
                args << "-x";
                // The patched server sends the real window size (software encoder if the
                // hardware one rejects it), so the picture fills the window: letterbox. Only
                // "center" draws it unscaled at its real size.
                args << (config->renderMode(id()) == "center" ? "--render-fit=unscaled"
                                                          : "--render-fit=letterbox");
            }
        }
    }
    if (!config->scrcpyServerPath().isEmpty()) {
        env.insert("SCRCPY_SERVER_PATH", config->scrcpyServerPath());
    }

    scrcpy->setProcessChannelMode(QProcess::MergedChannels);
    scrcpy->setProperty("scrcpyOutput", QByteArray());
    scrcpyProcess.insert(pkgId, scrcpy);
    updateKeepAwake();
    QPointer<QProcess> scrcpyGuard = scrcpy;
    connect(scrcpy, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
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
            updateKeepAwake();
            qDebug() << scrcpy->exitCode()<< scrcpy->exitStatus();
            // A scrcpy that dies with an error right after starting did not mirror anything.
            const qint64 aliveMs = QDateTime::currentMSecsSinceEpoch()
                                   - scrcpy->property("startedMs").toLongLong();
            if (scrcpy->exitCode() != 0 && aliveMs < 15000) {
                emit scrcpyFailed(id(), pkgId,
                                  scrcpy->property("scrcpyTail").toStringList().join('\n'));
            }
            if (!isAudioKey(pkgId) && config->coherenceEnabled(id()) &&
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
                updateKeepAwake();
                emit scrcpyFailed(id(), pkgId, scrcpy->errorString());
                if (!isAudioKey(pkgId) && config->coherenceEnabled(id()) &&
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


    // Mirror windows are silent unless audio is on for this device (default: on only when
    // coherence mode is off, as before).
    if(!isAudioKey(pkgId) && !config->audioEnabled(id())){
        args << "--no-audio";
    }
    args << params;
    args << "--window-title="+title;
    scrcpy->setProcessEnvironment(env);
    scrcpy->setWorkingDirectory(QFileInfo(config->scrcpyPath()).dir().absolutePath());
    scrcpy->start(scrcpyExe, args);
}

void Device::setLine(QString line) {
    _line = line;
    emit deviceUpdated(id());
}

bool Device::nulled(){
    return config == nullptr;
}

namespace { constexpr qint64 kContactWindowMs = 3 * 60 * 1000; }

bool Device::online()
{
    if (nulled() || status() == QLatin1String("offline"))
        return false;
    if (_adbPresent)
        return true;
    return _commandChannelUp || (_contact.isValid() && _contact.elapsed() < kContactWindowMs);
}

void Device::touchContact()
{
    _contact.start();
    refreshOnline();
}

void Device::refreshOnline()
{
    const bool now = online();
    if (now == _lastOnline)
        return;
    _lastOnline = now;
    emit deviceUpdated(id());
}

bool Device::isValidActivityName(const QString &name)
{
    static const QRegularExpression pattern(QRegularExpression::anchoredPattern(
        QStringLiteral("\\.?[A-Za-z_][A-Za-z0-9_]*([.$][A-Za-z_][A-Za-z0-9_]*)*")));
    return name.size() <= 200 && pattern.match(name).hasMatch();
}

bool Device::systemHasDesktopMode()
{
    if (_systemDesktop >= 0)
        return _systemDesktop == 1;
    bool has = false;
    const QString adb = config->adbPath();
    const BlockingResult feature = runBlocking(adb, QStringList()
        << "-s" << adbSerial() << "shell" << "pm" << "has-feature" << "android.software.freeform_window_management");
    has = feature.ok && feature.output.trimmed() == QLatin1String("true");
    if (!has) {
        // Android 14+/15: desktop windowing on external displays, switched on in developer options.
        const BlockingResult forced = runBlocking(adb, QStringList()
            << "-s" << adbSerial() << "shell" << "settings" << "get" << "global" << "force_desktop_mode_on_external_displays");
        has = forced.ok && forced.output.trimmed() == QLatin1String("1");
    }
    if (!has) {
        // Android 15+ builds with desktop windowing in the framework can set the windowing mode of a
        // display (freeform = 5): the command exists only there (Android 13 and older phones lack it).
        const BlockingResult help = runBlocking(adb, QStringList()
            << "-s" << adbSerial() << "shell" << "cmd" << "window" << "help");
        has = help.ok && help.output.contains(QLatin1String("set-display-windowing-mode"));
    }
    _systemDesktop = has ? 1 : 0;
    return has;
}

bool Device::useFupDesktopShell()
{
    const QString mode = config->desktopMode(id());
    if (mode == QLatin1String("fup"))
        return true;
    if (mode == QLatin1String("system"))
        return false;
    return !systemHasDesktopMode();
}

void Device::startDesktopShell(QProcess *scrcpy, const QString &line)
{
    if (scrcpy->property("desktopShellStarted").toBool()
        || scrcpyProcess.value(Defs::ActionVirtualDesktop, nullptr) != scrcpy)
        return;
    // The id is parsed by the same strict pattern the exit watcher uses (digits only).
    const int displayId = VirtualDisplayTaskParser::displayIdFromScrcpyLine(line);
    if (displayId <= 0)
        return;
    scrcpy->setProperty("desktopShellStarted", true);
    scrcpy->setProperty("vdDisplayId", displayId);
    // The phone has its own desktop mode (or the setting says so): leave it alone, FUP's shell
    // must not replace it.
    if (!useFupDesktopShell())
        return;
    if (config->desktopMode(id()) == QLatin1String("fup")) {
        // Workaround for phones without a desktop mode: allow freeform and resizable windows.
        startAdb(QStringList() << "-s" << adbSerial() << "shell"
                               << "settings put global enable_freeform_support 1; "
                                  "settings put global force_resizable_activities 1", nullptr);
    }
    const QStringList args = QStringList()
        << "-s" << adbSerial() << "shell" << "am" << "start" << "--display" << QString::number(displayId)
        << "-n" << QStringLiteral("org.santech.fup/.desktop.DesktopShellActivity");
    QPointer<QProcess> guard = scrcpy;
    startAdb(args, [this, guard](QProcess *adb) {
        const QString out = QString::fromUtf8(adb->readAll());
        const bool missing = out.contains("does not exist") || out.contains("Error type 3");
        if (adb->exitCode() == 0 && !missing && !out.contains("Error:"))
            return;
        if (guard.isNull())
            return;
        // Same failure path as a scrcpy that could not start: the window is closed and the
        // main window shows the message.
        const QString msg = missing
            ? QStringLiteral("The FUP companion app on the phone is missing or out of date, so "
                             "FUP Desktop cannot start. Install or update it from the FUP menu "
                             "and try again.")
            : QStringLiteral("FUP Desktop could not start on the virtual display: ")
                  + out.left(200);
        emit scrcpyFailed(id(), Defs::ActionVirtualDesktop, msg);
        stopScrcpy(Defs::ActionVirtualDesktop);
        emit appClosed(id(), Defs::ActionVirtualDesktop);
    });
}

QString Device::windowAction(const QString &pkg, const QString &action, int displayId)
{
    QProcess *scrcpy = scrcpyProcess.value(Defs::ActionVirtualDesktop, nullptr);
    if (scrcpy == nullptr || scrcpy->state() != QProcess::Running)
        return QStringLiteral("no_desktop");
    if (displayId <= 0 || scrcpy->property("vdDisplayId").toInt() != displayId)
        return QStringLiteral("bad_display");
    static const QSet<QString> actions = {"left", "right", "max", "center", "move_left", "move_right",
                                          "move_up", "move_down", "close"};
    if (!isValidPackageId(pkg) || !actions.contains(action))
        return QStringLiteral("bad_request");
    if (action == QLatin1String("close")) {
        startAdb(QStringList() << "-s" << adbSerial() << "shell" << "am" << "force-stop" << pkg, nullptr);
        return QString();
    }
    const QString display = QString::number(displayId);
    const QString script = QStringLiteral("dumpsys activity activities; echo @@SIZE; wm size -d %1; echo @@DPI; wm density -d %1")
                               .arg(display);
    QPointer<Device> self(this);
    const QString serial = adbSerial();
    startAdb(QStringList() << "-s" << serial << "shell" << script,
             [self, serial, pkg, action, displayId](QProcess *adb) {
        if (self.isNull())
            return;
        const QString out = QString::fromUtf8(adb->readAll());
        const int sizeAt = out.indexOf(QLatin1String("@@SIZE"));
        const int dpiAt = out.indexOf(QLatin1String("@@DPI"));
        if (sizeAt < 0 || dpiAt < 0)
            return;
        const QString dump = out.left(sizeAt);
        static const QRegularExpression sizeRe(QStringLiteral("(?:Override|Physical) size: (\\d+)x(\\d+)"));
        static const QRegularExpression dpiRe(QStringLiteral("(?:Override|Physical) density: (\\d+)"));
        // The override value, when present, is the one in effect: it is listed last.
        int w = 0, h = 0, dpi = 160;
        auto last = sizeRe.globalMatch(out.mid(sizeAt, dpiAt - sizeAt));
        while (last.hasNext()) { const auto m = last.next(); w = m.captured(1).toInt(); h = m.captured(2).toInt(); }
        auto lastDpi = dpiRe.globalMatch(out.mid(dpiAt));
        while (lastDpi.hasNext()) dpi = lastDpi.next().captured(1).toInt();
        if (w <= 0 || h <= 0)
            return;

        // The newest task of the package on this display (the dump lists the top one first).
        static const QRegularExpression rootRe(QStringLiteral("RootTask id=\\d+ bounds=\\[\\d+,\\d+\\]\\[\\d+,\\d+\\] displayId=(\\d+)"));
        static const QRegularExpression taskRe(QStringLiteral(
            "taskId=(\\d+): ([A-Za-z0-9_.]+)/\\S+ bounds=\\[(\\d+),(\\d+)\\]\\[(\\d+),(\\d+)\\]"));
        int currentDisplay = -1, taskId = -1, l = 0, t = 0, r = 0, b = 0;
        const QStringList lines = dump.split(QLatin1Char('\n'));
        for (const QString &line : lines) {
            const auto root = rootRe.match(line);
            if (root.hasMatch()) { currentDisplay = root.captured(1).toInt(); continue; }
            if (currentDisplay != displayId)
                continue;
            const auto task = taskRe.match(line);
            if (task.hasMatch() && task.captured(2) == pkg) {
                taskId = task.captured(1).toInt();
                l = task.captured(3).toInt(); t = task.captured(4).toInt();
                r = task.captured(5).toInt(); b = task.captured(6).toInt();
                break;
            }
        }
        if (taskId < 0)
            return;

        // Free area between the shell's status bar (28 dp) and taskbar (56 dp).
        const double px = dpi / 160.0;
        const int top = qRound(28 * px), bottom = h - qRound(56 * px);
        const int areaH = bottom - top;
        const int step = qRound(48 * px);
        int nl = l, nt = t, nr = r, nb = b;
        const int bw = r - l, bh = b - t;
        if (action == QLatin1String("left")) { nl = 0; nt = top; nr = w / 2; nb = bottom; }
        else if (action == QLatin1String("right")) { nl = w / 2; nt = top; nr = w; nb = bottom; }
        else if (action == QLatin1String("max")) { nl = 0; nt = top; nr = w; nb = bottom; }
        else if (action == QLatin1String("center")) {
            const int cw = w * 6 / 10, ch = areaH * 7 / 10;
            nl = (w - cw) / 2; nt = top + (areaH - ch) / 2; nr = nl + cw; nb = nt + ch;
        } else {
            int dx = 0, dy = 0;
            if (action == QLatin1String("move_left")) dx = -step;
            else if (action == QLatin1String("move_right")) dx = step;
            else if (action == QLatin1String("move_up")) dy = -step;
            else if (action == QLatin1String("move_down")) dy = step;
            nl = qBound(0, l + dx, qMax(0, w - bw)); nt = qBound(top, t + dy, qMax(top, bottom - bh));
            nr = nl + bw; nb = nt + bh;
        }
        self->startAdb(QStringList() << "-s" << serial << "shell" << "am" << "task" << "resize"
                                     << QString::number(taskId) << QString::number(nl) << QString::number(nt)
                                     << QString::number(nr) << QString::number(nb),
                       nullptr);
    });
    return QString();
}

QString Device::launchOnDesktopDisplay(const QString &pkg, const QString &activity, int displayId)
{
    QProcess *scrcpy = scrcpyProcess.value(Defs::ActionVirtualDesktop, nullptr);
    if (scrcpy == nullptr || scrcpy->state() != QProcess::Running)
        return QStringLiteral("no_desktop");
    // Only the display this device's own desktop window owns is accepted.
    if (displayId <= 0 || scrcpy->property("vdDisplayId").toInt() != displayId)
        return QStringLiteral("bad_display");
    if (!isValidPackageId(pkg) || !isValidActivityName(activity))
        return QStringLiteral("bad_request");
    const QString component = pkg + "/" + activity;
    // Apps open as floating windows (windowing mode 5, freeform) on the desktop display. A phone
    // that does not support it answers with an error: then the same app opens normally.
    QPointer<Device> self(this);
    const QString serial = adbSerial();
    startAdb(QStringList() << "-s" << serial << "shell" << "am" << "start" << "--display"
                           << QString::number(displayId) << "--windowingMode" << "5" << "-n" << component,
             [self, serial, displayId, component](QProcess *adb) {
        if (self.isNull())
            return;
        const QString out = QString::fromUtf8(adb->readAll());
        if (adb->exitCode() == 0 && !out.contains("Error") && !out.contains("Exception"))
            return;
        self->startAdb(QStringList() << "-s" << serial << "shell" << "am" << "start" << "--display"
                                     << QString::number(displayId) << "-n" << component,
                       [](QProcess *) {});
    });
    return QString();
}

bool Device::isValidPackageId(const QString &pkgId)
{
    // anchoredPattern is \A...\z: a trailing newline does not match, unlike "$".
    static const QRegularExpression pattern(QRegularExpression::anchoredPattern(
        QStringLiteral("[A-Za-z][A-Za-z0-9_]*(\\.[A-Za-z][A-Za-z0-9_]*)+")));
    return pattern.match(pkgId).hasMatch();
}

void Device::launchApp(const QString &pkgId)
{
    if (!isValidPackageId(pkgId)) {
        qWarning() << "refusing to launch invalid package id" << pkgId;
        return;
    }
    // The package id is validated above, so it is safe inside the device shell command.
    // The launcher intent of the package; "monkey" would switch the phone to automatic rotation.
    runInAdb("am start -a android.intent.action.MAIN -c android.intent.category.LAUNCHER -p " + pkgId);
}

int Device::scrcpyCount() {
    return scrcpyProcess.count();
}

void Device::processLaunchers(const QString strJson)
{
    if (appAdder != nullptr)
        appAdder->processStrJson(strJson);
}

bool Device::saveIcon(const QString fileName, const QByteArray body) {
    return appAdder != nullptr && appAdder->saveIcon(fileName, body);
}

bool Device::checkIcon(const QString fileName, const QByteArray &body) {
    return appAdder != nullptr && appAdder->checkIcon(fileName, body);
}

void Device::parseNotif(const QString body, QString deviceId)
{
    if(notifHere && notifHelper)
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

// ---------------------------------------------------------------------------------------------
// Contract v2: pairing token
// ---------------------------------------------------------------------------------------------

Device::TokenCheck Device::checkToken(const QString &presented)
{
    if (nulled())
        return TokenCheck::Bad;
    if (presented.isEmpty())
        return TokenCheck::Missing;
    if (presented.size() > 256)
        return TokenCheck::Bad;
    const QString stored = config->pairingToken(id());
    if (stored.isEmpty())
        return TokenCheck::Bad;
    return PairingAuth::constantTimeEquals(presented, stored) ? TokenCheck::Ok : TokenCheck::Bad;
}

void Device::markAuthenticated()
{
    if (!nulled())
        config->markDeviceV2(id());
    refreshPairing();
}

bool Device::legacyWindowOpen()
{
    return !nulled() && !config->authEnforced() && !config->isDeviceV2(id());
}

void Device::noteLegacyRequest()
{
    if (nulled() || legacyRequestSeen)
        return;
    legacyRequestSeen = true;
    refreshPairing();
}

bool Device::shouldLogLegacyRequest()
{
    const qint64 now = PairingAuth::monotonicMs();
    if (now - lastLegacyLogMs < 60000)
        return false;
    lastLegacyLogMs = now;
    return true;
}

void Device::sendPair(bool force)
{
    if (nulled())
        return;
    const qint64 now = PairingAuth::monotonicMs();
    if (force)
        unpairedByUser = false;
    else if (unpairedByUser)
        return;   // explicit user unpair: never re-pair automatically
    if (!force && now - lastPairMs < 30000)
        return;
    lastPairMs = now;
    pairSent = true;
    refreshPairing();
    const QString token = config->pairingToken(id());
    if (token.isEmpty())
        return;
    // Plain action name (the v1 actions keep their "fup:" prefix). The token only contains
    // [A-Za-z0-9_-], so it is shell safe even before quoting. It is never logged.
    QMap<QString, QString> extras;
    extras.insert("token", token);
    QMap<QString, int> intExtras;
    intExtras.insert("contract", 2);
    requestAction("pair", extras, intExtras, nullptr);
}

void Device::pairFromUser()
{
    if (nulled())
        return;
    if (isRemote()) {
        unpairedByUser = false;
        emit networkPairingNeeded(id());
        return;
    }
    sendPair(true);
}

void Device::sendWifiLocation()
{
    if (nulled() || isRemote() || !config->wifiAutoLink()
            || !config->uiSetting(QStringLiteral("wifi/enabled"), false).toBool())
        return;
    const QStringList addresses = WifiPairing::lanAddresses();
    if (addresses.isEmpty())
        return;
    // The phone keeps using Wi-Fi when the cable is pulled; the token is the one already sent.
    QMap<QString, QString> extras;
    extras.insert("h", addresses.join(QLatin1Char(',')));
    extras.insert("n", WifiPairing::hostName());
    QMap<QString, int> intExtras;
    intExtras.insert("p", Defs::serverPort);
    intExtras.insert("w", Defs::wsPort);
    requestAction("wifi", extras, intExtras, nullptr);
}

void Device::sendWake()
{
    if (nulled())
        return;
    const qint64 now = PairingAuth::monotonicMs();
    if (now - lastWakeMs < 10000)
        return;
    lastWakeMs = now;
    requestAction("connect");
}

void Device::warnTray(const QString &title, const QString &text)
{
    if (notifHelper)
        notifHelper->showInfo(title, text);
}

void Device::setPhoneHello(int contract, const QString &appVersion, int sdk, const QJsonObject &capabilities)
{
    Q_UNUSED(appVersion)
    _phoneSdk = sdk;
    _phoneContract = contract;
    _phoneCapabilities = capabilities;
    emit helloReceived(contract, capabilities);
}

// ---------------------------------------------------------------------------------------------
// Contract v2: command channel
// ---------------------------------------------------------------------------------------------

void Device::deliverCommandFailure(const CommandResult &result, const CommandCallback &callback)
{
    QPointer<Device> self(this);
    QTimer::singleShot(0, this, [self, result, callback]() {
        if (self.isNull())
            return;
        if (callback)
            callback(result);
        emit self->commandFinished(result);
    });
}

QString Device::sendCommand(const QString &type, const QJsonObject &fields,
                            CommandCallback callback, int timeoutMs)
{
    if (timeoutMs <= 0)
        timeoutMs = type.startsWith(QLatin1String("call_")) ? 3000 : 5000;

    CommandResult failure;
    if (commandServer == nullptr || !_commandChannelUp) {
        // No queue: the UI is expected to disable actions. The app is woken for the next try,
        // unless the user turned automatic reconnection off for this device.
        if (config->autoReconnect(id()))
            sendWake();
        failure.error = QStringLiteral("not_connected");
        failure.detail = QStringLiteral("command channel is down");
        deliverCommandFailure(failure, callback);
        return QString();
    }
    const QString commandId = commandServer->sendCommand(id(), type, fields, timeoutMs);
    if (commandId.isEmpty()) {
        failure.error = QStringLiteral("send_failed");
        failure.detail = QStringLiteral("could not send the command");
        deliverCommandFailure(failure, callback);
        return QString();
    }
    if (callback)
        pendingCallbacks.insert(commandId, callback);
    return commandId;
}

QString Device::notificationAction(const QString &key, int index, const QString &reply,
                                   qint64 postTime, CommandCallback callback)
{
    if (key.isEmpty() || key.size() > 1024 || index < 0 || index > 1000 || reply.size() > 4096) {
        CommandResult failure;
        failure.error = QStringLiteral("bad_request");
        deliverCommandFailure(failure, callback);
        return QString();
    }
    QJsonObject fields;
    fields.insert("key", key);
    fields.insert("index", index);
    if (!reply.isEmpty())
        fields.insert("reply", reply);
    if (postTime > 0)
        fields.insert("postTime", static_cast<double>(postTime));
    return sendCommand("notification_action", fields, callback);
}

QString Device::openNotification(const QString &key, int displayId, CommandCallback callback)
{
    if (key.isEmpty() || key.size() > 1024 || displayId < 0 || displayId > 100000) {
        CommandResult failure;
        failure.error = QStringLiteral("bad_request");
        deliverCommandFailure(failure, callback);
        return QString();
    }
    QJsonObject fields;
    fields.insert("key", key);
    fields.insert("displayId", displayId);
    return sendCommand("notification_open", fields, callback);
}

int Device::virtualDisplayId(const QString &pkgId) const
{
    const QProcess *p = scrcpyProcess.value(pkgId, nullptr);
    if (p == nullptr || p->state() != QProcess::Running)
        return 0;
    return p->property("vdDisplayId").toInt();
}

QString Device::dismissNotification(const QString &key, CommandCallback callback)
{
    if (key.isEmpty() || key.size() > 1024) {
        CommandResult failure;
        failure.error = QStringLiteral("bad_request");
        deliverCommandFailure(failure, callback);
        return QString();
    }
    QJsonObject fields;
    fields.insert("key", key);
    return sendCommand("dismiss", fields, callback);
}

namespace {
bool isValidCallId(const QString &callId)
{
    static const QRegularExpression pattern(
        QRegularExpression::anchoredPattern(QStringLiteral("[A-Za-z0-9_.-]{1,64}")));
    return pattern.match(callId).hasMatch();
}
} // namespace

static QString sendCallCommand(Device *device, const char *type, const QString &callId,
                               Device::CommandCallback callback)
{
    QJsonObject fields;
    fields.insert("callId", callId);
    return device->sendCommand(QString::fromLatin1(type), fields, callback);
}

QString Device::answerCall(const QString &callId, CommandCallback callback)
{
    if (!isValidCallId(callId)) {
        CommandResult failure;
        failure.error = QStringLiteral("bad_request");
        deliverCommandFailure(failure, callback);
        return QString();
    }
    return sendCallCommand(this, "call_answer", callId, callback);
}

QString Device::rejectCall(const QString &callId, CommandCallback callback)
{
    if (!isValidCallId(callId)) {
        CommandResult failure;
        failure.error = QStringLiteral("bad_request");
        deliverCommandFailure(failure, callback);
        return QString();
    }
    return sendCallCommand(this, "call_reject", callId, callback);
}

QString Device::hangupCall(const QString &callId, CommandCallback callback)
{
    if (!isValidCallId(callId)) {
        CommandResult failure;
        failure.error = QStringLiteral("bad_request");
        deliverCommandFailure(failure, callback);
        return QString();
    }
    return sendCallCommand(this, "call_hangup", callId, callback);
}

void Device::setCommandChannelUp(bool up)
{
    if (_commandChannelUp == up)
        return;
    _commandChannelUp = up;
    if (up)
        _contact.start();
    refreshOnline();
    refreshPairing();
    if (!up && callActive) {
        // After a reconnect the phone sends a snapshot when a call is still active.
        callActive = false;
        emit callStateChanged(QStringLiteral("idle"), QStringLiteral("unknown"), QString(),
                              QString(), activeCallId, QDateTime::currentMSecsSinceEpoch());
    }
    emit commandChannelChanged(up);
}

void Device::handleCommandResult(const CommandResult &result)
{
    const CommandCallback callback = pendingCallbacks.take(result.id);
    if (callback)
        callback(result);
    emit commandFinished(result);
}

void Device::handleCallState(const QJsonObject &message)
{
    const QString state = message.value("state").toString();
    if (state != QLatin1String("ringing") && state != QLatin1String("offhook")
            && state != QLatin1String("idle"))
        return;
    QString direction = message.value("direction").toString();
    if (direction != QLatin1String("incoming") && direction != QLatin1String("outgoing"))
        direction = QStringLiteral("unknown");
    const QString callId = message.value("callId").toString();
    const QString safeCallId = isValidCallId(callId) ? callId : QString();
    const QString number = message.value("number").toString().left(64);
    const QString displayName = message.value("displayName").toString().left(256);
    const qint64 timestamp = static_cast<qint64>(message.value("timestamp").toDouble(0));

    callActive = state != QLatin1String("idle");
    activeCallId = safeCallId;
    emit callStateChanged(state, direction, number, displayName, safeCallId, timestamp);
}

// ---------------------------------------------------------------------------------------------
// UI support: pairing state, notification routing, call audio
// ---------------------------------------------------------------------------------------------

Device::PairingState Device::pairingState()
{
    if (nulled())
        return PairingState::Unpaired;
    if (config->isDeviceV2(id()))
        return PairingState::Paired;
    // connectDevice() broadcasts the token on every connect, so pairSent alone says nothing
    // about the phone: Legacy wins once it answered with plain v1 requests, Pending lasts only
    // while nothing (or only v2 traffic without a token yet) has arrived.
    if (legacyRequestSeen)
        return PairingState::Legacy;
    if (pairSent)
        return PairingState::Pending;
    return PairingState::Unpaired;
}

void Device::refreshPairing()
{
    const PairingState state = pairingState();
    if (state == lastPairingState && _commandChannelUp == lastWsUp)
        return;
    lastPairingState = state;
    lastWsUp = _commandChannelUp;
    emit pairingChanged();
}

void Device::unpair()
{
    if (nulled())
        return;
    // Tell the phone first so it drops its token; otherwise it re-pairs within a second.
    requestAction("unpair");
    unpairedByUser = true;
    config->resetPairing(id());
    pairSent = false;
    legacyRequestSeen = false;
    if (commandServer != nullptr)
        commandServer->closeDevice(id());
    refreshPairing();
}

NotificationHelper::Route Device::notificationRoute(bool hasOtp, const QString &pkgId)
{
    if (nulled())
        return NotificationHelper::Route::Tray;
    if (config->uiSetting("ui/popupsPaused", false).toBool())
        return NotificationHelper::Route::Silent;
    // Notifications switched off for this device: kept for the helper's bookkeeping, never shown
    // (no popup card, no native or tray message).
    if (!config->notificationsEnabled(id()))
        return NotificationHelper::Route::Silent;
    // Apps the user switched off in the device settings.
    if (!pkgId.isEmpty() && !config->appNotificationsEnabled(id(), pkgId))
        return NotificationHelper::Route::Silent;
    if (config->notificationStyle() == QLatin1String("system")) {
#ifdef Q_OS_MACOS
        return NotificationHelper::Route::Native;
#else
        // Tray messages have no buttons: an OTP notification goes to the FUP popup, which has Copy.
        if (!hasOtp)
            return NotificationHelper::Route::Tray;
#endif
    }
    if (pairingState() == PairingState::Paired && _commandChannelUp
            && !popup_style::systemIsBusy())
        return NotificationHelper::Route::Popup;
    return NotificationHelper::Route::Tray;
}

bool Device::callListenRunning() const
{
    return scrcpyProcess.contains(Defs::ActionCallAudio);
}

void Device::startCallListen()
{
    // Audio only: no video, no control, no window. `voice-call` captures the call audio and the
    // call microphone together (uplink and downlink).
    QStringList params;
    params << "--no-video" << "--no-control" << "--no-window"
           << "--audio-source=voice-call";
    runScrcpy(Defs::ActionCallAudio, QStringLiteral("FUP call audio"), params);
}

void Device::stopCallListen()
{
    stopScrcpy(Defs::ActionCallAudio);
}
