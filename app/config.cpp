#include "config.h"
#include <QDir>
#include <QStandardPaths>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QUrl>
#include <QtWidgets/qapplication.h>
#include "pairing_auth.h"

QString Config::adbDefaultPath = "adb";
QString Config::scrcpyDefaultPath = "scrcpy";
QString Config::scrcpyServerDefaultPath = "";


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

static QString resolveExecutable(const QString &name) {
    if (name.isEmpty() || QFileInfo(name).isAbsolute()) {
        return name;
    }
    QString found = QStandardPaths::findExecutable(name);
    if (found.isEmpty()) {
        // An app opened from Finder or the dock has a minimal PATH: try the usual tool folders.
        found = QStandardPaths::findExecutable(
            name, QStringList() << "/opt/homebrew/bin" << "/usr/local/bin" << "/usr/bin");
    }
    return found.isEmpty() ? name : found;
}

QString Config::adbPath(bool forRun) {
    if(_adbPath.startsWith("!") && forRun){
        return resolveExecutable(adbDefaultPath);
    }
    return _adbPath;
}

QString Config::scrcpyPath(bool forRun) {
    if(_scrcpyPath.startsWith("!") && forRun) {
        return resolveExecutable(scrcpyDefaultPath);
    }
    return _scrcpyPath;
}

QString Config::scrcpyServerPath(bool forRun) {
    if(_scrpcyServerPath.startsWith("!") && forRun){
        return scrcpyServerDefaultPath ;
    }
    return _scrpcyServerPath;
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

QVariant Config::uiSetting(const QString &key, const QVariant &defaultValue) {
    QSettings set(settingsFilePath(), QSettings::IniFormat);
    return set.value(key, defaultValue);
}

void Config::setUiSetting(const QString &key, const QVariant &value) {
    prepareSettingsFile();
    QSettings set(settingsFilePath(), QSettings::IniFormat);
    set.setValue(key, value);
    set.sync();
    restrictSettingsFile();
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
