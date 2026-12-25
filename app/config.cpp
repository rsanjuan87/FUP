#include "config.h"
#include <QDir>
#include <QStandardPaths>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QUrl>
#include <QtWidgets/qapplication.h>
#include "pairing_auth.h"
#include "tools_manager.h"

QString Config::adbDefaultPath = "adb";
QString Config::scrcpyDefaultPath = "scrcpy";
QString Config::scrcpyServerDefaultPath = "";
const QString Config::defaultToolsManifestUrl = QStringLiteral(
    "https://github.com/rsanjuan87/scrcpy/releases/latest/download/tools_manifest.json");


AppConfig::AppConfig(QObject *){}

namespace {
QString settingsFilePath() {
    return QDir::homePath()+"/.config/org.santech.FUP";
}

/// The file holds pairing tokens: it is created empty with owner-only permissions before
/// QSettings writes anything, so the secret is never in a world-readable file.
void prepareSettingsFile() {
    const QString path = settingsFilePath();
    if (QFileInfo::exists(path))
        return;
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (file.open(QIODevice::WriteOnly))
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
}

/// QSettings replaces the file when it saves: make sure the result is still owner-only.
void restrictSettingsFile() {
    QFile::setPermissions(settingsFilePath(), QFile::ReadOwner | QFile::WriteOwner);
}

/// Serials and package ids come from outside: encode them so they cannot add key levels.
QString settingsKey(const QString &value) {
    return QString::fromLatin1(QUrl::toPercentEncoding(value));
}
} // namespace

Config::Config(QObject *parent) : QObject(parent)
{
    load();
}

// Resolution order for the three tools (see ToolsManager::resolve): the managed install made by
// the wizard, then the custom path the user set (a stored value without the "!" prefix), then
// the system install found in PATH and the usual tool folders.
QString Config::adbPath(bool forRun) {
    if (!forRun)
        return _adbPath;
    return ToolsManager::instance().resolve(ToolsManager::Adb, _adbPath);
}

QString Config::scrcpyPath(bool forRun) {
    if (!forRun)
        return _scrcpyPath;
    return ToolsManager::instance().resolve(ToolsManager::Scrcpy, _scrcpyPath);
}

QString Config::scrcpyServerPath(bool forRun) {
    if (!forRun)
        return _scrpcyServerPath;
    return ToolsManager::instance().resolve(ToolsManager::ScrcpyServer, _scrpcyServerPath);
}

QString Config::customScreenSize(bool forRun){
    if(forRun){
        return _customScreenSize.startsWith("!")
        ? ""
        : _customScreenSize.remove("!");
    }else{
        return _customScreenSize;
    }
}

void Config::setAdbPath(QString v) { _adbPath = v; }

void Config::setScrcpyPath(QString v) { _scrcpyPath = v; }

void Config::setScrcpyServerPath(QString v) { _scrpcyServerPath = v; }

/// True when a stored tool path must be replaced by the system install: it points to a file
/// that is gone, or to the old developer scrcpy fork build.
static bool isStaleToolPath(const QString &path) {
    if (path.isEmpty() || path.startsWith("!"))
        return false;
    if (path.contains("/builddir/") || path.contains("/Projects/contrib/scc/")
            || path.contains("/FUP/app/scrcpy/"))
        return true;
    return QFileInfo(path).isAbsolute() && !QFileInfo::exists(path);
}

void Config::clearDevs() {
    while (devs.size() > 0) {
        DevConfig *dev = devs.take(devs.firstKey());
        while (dev->apps.size() > 0) {
            AppConfig *app = dev->apps.take(dev->apps.firstKey());
            delete app;
        }
        delete dev;
    }
}

void Config::load(){
    QSettings set(settingsFilePath(),QSettings::IniFormat);
    tokenCache.clear();
    v2Cache.clear();
    set.beginGroup("main");
    _adbPath = set.value("adbPath", _adbPath /*"!"+adbDefaultPath*/).toString();
    _scrcpyPath = set.value("scrcpyPath", _scrcpyPath/*"!"+scrcpyDefaultPath*/).toString();
    _scrpcyServerPath = set.value("scrpcyServerPath", _scrpcyServerPath/*"!"+scrcpyServerDefaultPath*/).toString();
    set.endGroup(); // main

    bool migrated = false;
    if (isStaleToolPath(_adbPath)) {
        _adbPath = "!" + adbDefaultPath;
        migrated = true;
    }
    if (isStaleToolPath(_scrcpyPath)) {
        _scrcpyPath = "!" + scrcpyDefaultPath;
        migrated = true;
    }
    if (isStaleToolPath(_scrpcyServerPath)) {
        _scrpcyServerPath = scrcpyServerDefaultPath;
        migrated = true;
    }

    set.beginGroup("pairing");
    _authMode = set.value("authMode", "warn").toString() == "enforce" ? "enforce" : "warn";
    set.endGroup(); // pairing

    set.beginGroup("device");
    coherenceMode = set.value("coherence", true).toBool();
    _customScreenSize = set.value("customScreenSize").toString();
    _videoCodec = set.value("videoCodec", "h264").toString();
    _flexDisplay = set.value("flexDisplay", true).toBool();
    setRenderMode(set.value("renderMode",
                            set.value("scaleToWindow", true).toBool() ? "scale" : "center").toString());
    if (_videoCodec != "h264" && _videoCodec != "h265" && _videoCodec != "av1")
        _videoCodec = "h264";
    set.endGroup(); // device

    clearDevs();
    set.beginGroup("devices");
    QStringList dkeys = set.childGroups();
    foreach(QString devId, dkeys){
        set.beginGroup(devId);
        DevConfig* dev = new DevConfig();
        dev->load(&set);
        devs.insert(devId, dev);
        set.endGroup(); // devId
    }
    set.endGroup(); // devices
    if (migrated)
        save();
    emit loaded();
}

void Config::save(){
    prepareSettingsFile();
    QSettings set(settingsFilePath(),QSettings::IniFormat);

    set.beginGroup("main");
    set.setValue("adbPath", _adbPath);
    set.setValue("scrcpyPath", _scrcpyPath);
    set.setValue("scrpcyServerPath", _scrpcyServerPath);
    set.endGroup();//main

    set.beginGroup("device");
    set.setValue("coherence", coherenceMode);
    set.setValue("customScreenSize", _customScreenSize);
    set.setValue("videoCodec", _videoCodec);
    set.setValue("flexDisplay", _flexDisplay);
    set.setValue("renderMode", _renderMode);
    set.endGroup();//device



    set.beginGroup("devices");
    QStringList dkeys = devs.keys();
    foreach(QString devId, dkeys){
        set.beginGroup(devId);
        DevConfig* dev = devs.value(devId);
        dev->save(&set);
        set.endGroup(); // devId
    }
    set.endGroup(); // devices

    set.sync();
    restrictSettingsFile();
    emit saved();
}

void Config::customScreenSize(QString v) { _customScreenSize = v; }

Config::~Config() {
    clearDevs();
}

QString Config::screenSize4Pkg(QString devId, QString pkgId) {
    if (devs.contains(devId)){
        DevConfig *dev = devs.value(devId);
        if(dev->apps.contains(pkgId)){
            return dev->apps.value(pkgId)->screenSize();
        }else{
            return dev->screenSize();
        }
    }else{
        return "";
    }
}

void Config::setScreenSize4Pkg(QString devId, QString size, QString pkgId) {
    // scrcpy logs the size on every frame change: touch the INI file only when it changed.
    DevConfig* dev = devs.value(devId, nullptr);
    bool changed = false;
    if (dev == nullptr) {
        dev = new DevConfig();
        devs.insert(devId, dev);
        changed = true;
    }
    if(pkgId.isEmpty()){
        if (dev->screenSize(false) != size) {
            dev->screenSize(size);
            changed = true;
        }
    }else{
        AppConfig* app = dev->apps.value(pkgId, nullptr);
        if (app == nullptr) {
            app = new AppConfig();
            dev->apps.insert(pkgId, app);
            changed = true;
        }
        if (app->screenSize(false) != size) {
            app->screenSize(size);
            changed = true;
        }
    }
    if (changed)
        save();
}

QVariant Config::deviceSetting(const QString &devId, const QString &name, const QVariant &defaultValue) {
    if (devId.isEmpty())
        return defaultValue;
    return readSetting("deviceSettings/" + settingsKey(devId) + "/" + name, defaultValue);
}

void Config::setDeviceSetting(const QString &devId, const QString &name, const QVariant &value) {
    if (devId.isEmpty())
        return;
    const QString key = "deviceSettings/" + settingsKey(devId) + "/" + name;
    if (!value.isValid() || (value.type() == QVariant::String && value.toString().isEmpty())) {
        prepareSettingsFile();
        QSettings set(::settingsFilePath(), QSettings::IniFormat);
        set.remove(key);
        set.sync();
        restrictSettingsFile();
        return;
    }
    writeSetting(key, value);
}

void Config::clearDeviceSettings(const QString &devId) {
    if (devId.isEmpty())
        return;
    prepareSettingsFile();
    QSettings set(::settingsFilePath(), QSettings::IniFormat);
    set.remove("deviceSettings/" + settingsKey(devId));
    set.sync();
    restrictSettingsFile();
}

QString Config::ownScreenSize(const QString &devId, const QString &pkgId) {
    DevConfig *dev = devs.value(devId, nullptr);
    if (!dev)
        return QString();
    if (pkgId.isEmpty())
        return dev->screenSize(false);
    AppConfig *app = dev->apps.value(pkgId, nullptr);
    return app ? app->screenSize(false) : QString();
}

QMap<QString, QString> Config::appScreenSizes(const QString &devId) {
    QMap<QString, QString> out;
    DevConfig *dev = devs.value(devId, nullptr);
    if (!dev)
        return out;
    for (auto it = dev->apps.constBegin(); it != dev->apps.constEnd(); ++it) {
        const QString size = it.value()->screenSize(false);
        if (!size.isEmpty())
            out.insert(it.key(), size);
    }
    return out;
}

void Config::removeScreenSize4Pkg(const QString &devId, const QString &pkgId) {
    DevConfig *dev = devs.value(devId, nullptr);
    if (!dev)
        return;
    if (pkgId.isEmpty()) {
        if (dev->screenSize(false).isEmpty())
            return;
        dev->screenSize(QString());
    } else {
        AppConfig *app = dev->apps.take(pkgId);
        if (!app)
            return;
        delete app;
        // save() only rewrites existing keys: drop the group of the removed app from the file.
        prepareSettingsFile();
        QSettings set(::settingsFilePath(), QSettings::IniFormat);
        set.remove("devices/" + devId + "/apps/" + pkgId);
        set.sync();
    }
    save();
}

QString Config::videoCodec(const QString &devId) {
    const QString v = deviceSetting(devId, "videoCodec").toString();
    return (v == "h264" || v == "h265" || v == "av1") ? v : _videoCodec;
}

QString Config::renderMode(const QString &devId) {
    const QString v = deviceSetting(devId, "renderMode").toString();
    return (v == "scale" || v == "center" || v == "force") ? v : _renderMode;
}

bool Config::flexDisplay(const QString &devId) {
    const QVariant v = deviceSetting(devId, "flexDisplay");
    return v.isValid() ? v.toBool() : _flexDisplay;
}

bool Config::audioEnabled(const QString &devId) {
    const QString v = deviceSetting(devId, "audio").toString();
    if (v == "on")
        return true;
    if (v == "off")
        return false;
    return !coherenceEnabled(devId);
}

bool Config::coherenceEnabled(const QString &devId) {
    const QString v = deviceSetting(devId, "coherence").toString();
    if (v == "on")
        return true;
    if (v == "off")
        return false;
    return coherenceMode;
}

bool Config::notificationsEnabled(const QString &devId) {
    return deviceSetting(devId, "notifications", true).toBool();
}

QStringList Config::notificationBlockedApps(const QString &devId) {
    return deviceSetting(devId, "notifBlocked").toString().split(QLatin1Char(','), Qt::SkipEmptyParts);
}

bool Config::appNotificationsEnabled(const QString &devId, const QString &pkgId) {
    return !notificationBlockedApps(devId).contains(pkgId);
}

void Config::setAppNotificationsEnabled(const QString &devId, const QString &pkgId, bool enabled) {
    if (pkgId.isEmpty() || pkgId.contains(QLatin1Char(',')))
        return;
    QStringList blocked = notificationBlockedApps(devId);
    blocked.removeAll(pkgId);
    if (!enabled)
        blocked << pkgId;
    blocked.sort();
    setDeviceSetting(devId, "notifBlocked", blocked.join(QLatin1Char(',')));
}

bool Config::callsEnabled(const QString &devId) {
    return deviceSetting(devId, "calls", true).toBool();
}

bool Config::wifiAutoLink() {
    return uiSetting(QStringLiteral("wifi/autoLink"), true).toBool();
}

QString Config::desktopMode(const QString &devId) {
    const QString v = deviceSetting(devId, "desktopMode").toString();
    return (v == "system" || v == "fup") ? v : QStringLiteral("auto");
}

bool Config::autoReconnect(const QString &devId) {
    return deviceSetting(devId, "autoReconnect", true).toBool();
}

bool Config::otpAutoCopy() {
    return uiSetting(QStringLiteral("ui/otpAutoCopy"), true).toBool();
}

void Config::setOtpAutoCopy(bool enabled) {
    setUiSetting(QStringLiteral("ui/otpAutoCopy"), enabled);
}

bool Config::otpAutoCopy(const QString &devId) {
    const QString mode = deviceSetting(devId, "otpAutoCopy").toString();
    if (mode == QLatin1String("on"))
        return true;
    if (mode == QLatin1String("off"))
        return false;
    return otpAutoCopy();
}

int Config::displayDpi(const QString &devId, const QString &mode) {
    const int dpi = deviceSetting(devId, "dpi." + mode, 0).toInt();
    return (dpi >= 72 && dpi <= 640) ? dpi : 0;
}

QString Config::pairingToken(const QString &serial) {
    if (serial.isEmpty())
        return QString();
    const QString cached = tokenCache.value(serial);
    if (!cached.isEmpty())
        return cached;

    const QString key = "pairing/" + settingsKey(serial) + "/token";
    prepareSettingsFile();
    QSettings set(settingsFilePath(), QSettings::IniFormat);
    QString token = set.value(key).toString();
    if (!PairingAuth::isWellFormedToken(token)) {
        token = PairingAuth::generateToken();
        set.setValue(key, token);
        set.sync();
        restrictSettingsFile();
    }
    tokenCache.insert(serial, token);
    return token;
}

bool Config::isDeviceV2(const QString &serial) {
    if (serial.isEmpty())
        return false;
    if (v2Cache.contains(serial))
        return true;
    QSettings set(settingsFilePath(), QSettings::IniFormat);
    const bool v2 = set.value("pairing/" + settingsKey(serial) + "/v2", false).toBool();
    if (v2)
        v2Cache.insert(serial);
    return v2;
}

void Config::markDeviceV2(const QString &serial) {
    if (serial.isEmpty() || v2Cache.contains(serial))
        return;
    prepareSettingsFile();
    QSettings set(settingsFilePath(), QSettings::IniFormat);
    set.setValue("pairing/" + settingsKey(serial) + "/v2", true);
    set.sync();
    restrictSettingsFile();
    v2Cache.insert(serial);
}

QString Config::authMode() {
    return _authMode;
}

bool Config::authEnforced() {
    return _authMode == "enforce";
}

void Config::setAuthMode(const QString &mode) {
    _authMode = mode == "enforce" ? "enforce" : "warn";
    prepareSettingsFile();
    QSettings set(settingsFilePath(), QSettings::IniFormat);
    set.setValue("pairing/authMode", _authMode);
    set.sync();
    restrictSettingsFile();
}

bool Config::isUrlLaunchApproved(const QString &deviceId, const QString &pkgId) {
    if (deviceId.isEmpty() || pkgId.isEmpty())
        return false;
    QSettings set(settingsFilePath(), QSettings::IniFormat);
    return set.value("urlLaunch/" + settingsKey(deviceId) + "/" + settingsKey(pkgId), false).toBool();
}

void Config::setUrlLaunchApproved(const QString &deviceId, const QString &pkgId) {
    if (deviceId.isEmpty() || pkgId.isEmpty())
        return;
    prepareSettingsFile();
    QSettings set(settingsFilePath(), QSettings::IniFormat);
    set.setValue("urlLaunch/" + settingsKey(deviceId) + "/" + settingsKey(pkgId), true);
    set.sync();
    restrictSettingsFile();
}

QString Config::settingsFilePath() {
    return ::settingsFilePath();
}

QVariant Config::readSetting(const QString &key, const QVariant &defaultValue) {
    QSettings set(::settingsFilePath(), QSettings::IniFormat);
    return set.value(key, defaultValue);
}

void Config::writeSetting(const QString &key, const QVariant &value) {
    prepareSettingsFile();
    QSettings set(::settingsFilePath(), QSettings::IniFormat);
    set.setValue(key, value);
    set.sync();
    restrictSettingsFile();
}

QVariant Config::uiSetting(const QString &key, const QVariant &defaultValue) {
    return readSetting(key, defaultValue);
}

QString Config::notificationStyle() {
#ifdef Q_OS_MACOS
    const QString defaultStyle = QStringLiteral("system");
#else
    const QString defaultStyle = QStringLiteral("popup");
#endif
    return uiSetting(QStringLiteral("ui/notificationStyle"), defaultStyle).toString();
}

void Config::setUiSetting(const QString &key, const QVariant &value) {
    writeSetting(key, value);
}

bool Config::checkUpdates() {
    return readSetting("tools/checkUpdates", true).toBool();
}

void Config::setCheckUpdates(bool v) {
    writeSetting("tools/checkUpdates", v);
}

QString Config::toolsManifestUrl() {
    const QString url = readSetting("tools/manifestUrl").toString().trimmed();
    return url.isEmpty() ? defaultToolsManifestUrl : url;
}

void Config::setToolsManifestUrl(const QString &url) {
    writeSetting("tools/manifestUrl", url.trimmed());
}

bool Config::onboardingDone() {
    return readSetting("tools/onboardingDone", false).toBool();
}

void Config::setOnboardingDone(bool v) {
    writeSetting("tools/onboardingDone", v);
}

QString Config::uiSerialKey(const QString &serial) {
    return settingsKey(serial);
}

void Config::resetPairing(const QString &serial) {
    if (serial.isEmpty())
        return;
    prepareSettingsFile();
    QSettings set(settingsFilePath(), QSettings::IniFormat);
    set.remove("pairing/" + settingsKey(serial));
    set.sync();
    restrictSettingsFile();
    tokenCache.remove(serial);
    v2Cache.remove(serial);
}
