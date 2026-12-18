#include "Defs.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

QString Defs::ActionMainScreen = "_mainScreen";
QString Defs::ActionVirtualDesktop = "_desktop";
QString Defs::ActionAudio = "_audio";
QString Defs::ActionCallAudio = "_call_audio";


QString Defs::KEY_NOTIFICACTION_CHANNEL = "NOTIFICATION_CHANNEL";
QString Defs::KEY_PACKAGE_ID = "org.santech.fup";

QString Defs::KEY_GET_PACKAGES = "fup:packages";

QString Defs::KEY_GET_PACKAGE_INFO = "fup:packages_info";
QString Defs::KEY_GET_PACKAGE_ICON = "fup:packages_icon";

QString Defs::KEY_GET_LAUNCHERS ="fup:get_launchers";
QString Defs::KEY_GET_LABEL ="fup:label";
QString Defs::KEY_LAUNCHERS_FILE ="launchers.json";

QString Defs::KEY_SAVED_PACKAGE_ICON = "fup:icon_saved";

QString Defs::KEY_RUN_PACKAGE = "fup:run_package";

QString Defs::KEY_START_SERVICE = "fup:start_service";
QString Defs::KEY_STOP_SERVICE = "fup:stop_service";


QString Defs::KEY_LAUCH_ACTIVITY = "fup:launch_activity";

QString Defs::KEY_GET_NOTIFICATIONS_STATUS = "fup:get_notifications_status";
QString Defs::KEY_GET_REQUEST_NOTIFICATIONS_ACCESS = "fup:request_notifications_access";

int Defs::serverPort = 44333;
int Defs::wsPort = 44334;

QString Defs::UrlScheme = "fup";
QString Defs::UrlHostLaunch = "launch";
QString Defs::UrlHostHome = "home";
QString Defs::UrlHostNotify = "notify";

QString Defs::getPackagesKey(){return Defs::actionHeader(Defs::KEY_GET_PACKAGES);};

QString Defs::actionHeader(QString action){return "echo \""+action+"\" &&";}

QString Defs::localIconsPath(const QString id){
    return localPath(id)+"/icons/";
}

QString Defs::localWallpaperPath(const QString id){
    return localPath(id)+"/wallpaper.jpg";
}

QString Defs::sanitizeDeviceId(const QString &id){
    QString out;
    out.reserve(id.size());
    for (const QChar c : id) {
        if (c == QLatin1Char('/') || c == QLatin1Char('\\') || c == QLatin1Char(':')
            || c.unicode() < 0x20 || c.unicode() == 0x7f)
            out.append(QLatin1Char('_'));
        else
            out.append(c);
    }
    while (out.contains(QLatin1String("..")))
        out.replace(QLatin1String(".."), QLatin1String("._"));
    if (out == QLatin1String("."))
        out = QStringLiteral("_");
    return out;
}

QString Defs::cacheRoot(){
    // Per-user cache folder (never the shared temp folder, where another local user could
    // pre-create or read it).
    // Optional override FUP_CACHE_DIR (QA isolation: CacheLocation ignores $HOME on macOS).
    // Must be an absolute path without ".."; otherwise it is ignored. The folder is created
    // owner-only by ensurePrivateDir(), like the default root.
    QString base;
    const QString override = qEnvironmentVariable("FUP_CACHE_DIR");
    if (!override.isEmpty() && QDir::isAbsolutePath(override)
            && !override.split(QRegularExpression("[/\\\\]")).contains(QStringLiteral("..")))
        base = QDir::cleanPath(override);
    if (base.isEmpty())
        base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (base.isEmpty())
        base = QDir::homePath() + "/.cache/FUP";
    return base;
}

QString Defs::localPath(const QString id){
    return cacheRoot()+"/"+Defs::KEY_PACKAGE_ID+"/"+sanitizeDeviceId(id)+"/";
}

bool Defs::ensurePrivateDir(const QString &path){
    const bool ok = QDir().mkpath(path);
    const QFile::Permissions ownerOnly = QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner;
    const QString root = QDir::cleanPath(localPath(QString()));
    QString current = QDir::cleanPath(path);
    // Only folders inside the FUP cache root are touched.
    while (current.startsWith(root) && current.size() >= root.size()) {
        QFile::setPermissions(current, ownerOnly);
        if (current == root)
            break;
        current = QFileInfo(current).path();
    }
    return ok;
}

bool Defs::isSafePathComponent(const QString &value){
    if (value.isEmpty() || value.size() > 255 || value == "." || value == "..")
        return false;
    for (const QChar c : value) {
        if (c == QLatin1Char('/') || c == QLatin1Char('\\') || c == QLatin1Char(':')
            || c.unicode() < 0x20 || c.unicode() == 0x7f)
            return false;
    }
    return true;
}

QString Defs::safeIconFile(const QString &deviceId, const QString &name){
    if (!isSafePathComponent(name))
        return QString();
    const QString iconsDir = QDir(localIconsPath(deviceId)).canonicalPath();
    if (iconsDir.isEmpty())
        return QString();
    const QFileInfo file(iconsDir + "/" + name);
    if (!file.isFile())
        return QString();
    // A symbolic link must not lead out of the icons folder.
    const QString canonical = file.canonicalFilePath();
    if (!canonical.startsWith(iconsDir + "/"))
        return QString();
    return canonical;
}

bool Defs::isValidScreenSize(const QString &value){
    static const QRegularExpression pattern(
        QRegularExpression::anchoredPattern(QStringLiteral("\\d{1,5}x\\d{1,5}")));
    return pattern.match(value).hasMatch();
}

bool Defs::isLocalHostHeader(const QString &hostHeader){
    static const QRegularExpression pattern(
        QRegularExpression::anchoredPattern(
            QStringLiteral("(localhost|127\\.0\\.0\\.1|\\[::1\\])(:\\d{1,5})?")),
        QRegularExpression::CaseInsensitiveOption);
    return pattern.match(hostHeader).hasMatch();
}

bool Defs::isValidRemoteId(const QString &id){
    static const QRegularExpression pattern(
        QRegularExpression::anchoredPattern(QStringLiteral("wifi-[A-Za-z0-9]{8,32}")));
    return pattern.match(id).hasMatch();
}
