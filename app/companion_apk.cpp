#include "companion_apk.h"

#include "Defs.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <QtDebug>

namespace CompanionApk {

namespace {

QString shippedApkPath()
{
    const QString dir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        qEnvironmentVariable("FUP_APK"),
        dir + "/../Resources/fup.apk",
        dir + "/fup.apk",
        dir + "/../share/fup/fup.apk",
    };
    for (const QString &c : candidates)
        if (!c.isEmpty() && QFileInfo::exists(c))
            return QFileInfo(c).absoluteFilePath();
    return QString();
}

QString cacheDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
           + QStringLiteral("/companion");
}

Info load()
{
    Info info;
    const QString shipped = shippedApkPath();
    if (shipped.isEmpty()) {
        info.problem = QStringLiteral("no fup.apk next to the desktop app");
        return info;
    }
    QFile metaFile(shipped + QStringLiteral(".json"));
    if (!metaFile.open(QIODevice::ReadOnly)) {
        info.problem = QStringLiteral("fup.apk.json is missing");
        return info;
    }
    const QJsonObject meta = QJsonDocument::fromJson(metaFile.read(16 * 1024)).object();
    if (meta.value("package").toString() != Defs::KEY_PACKAGE_ID) {
        info.problem = QStringLiteral("fup.apk.json names another package");
        return info;
    }
    info.versionCode = meta.value("versionCode").toInt();
    info.minSdk = meta.value("minSdk").toInt();
    info.versionName = meta.value("versionName").toString().left(64);
    info.sha256 = meta.value("sha256").toString().toLower();
    if (info.versionCode <= 0 || info.sha256.size() != 64) {
        info.problem = QStringLiteral("fup.apk.json is incomplete");
        return info;
    }
    if (sha256File(shipped) != info.sha256) {
        info.problem = QStringLiteral("fup.apk does not match its sha256");
        return info;
    }

    // Mirror into the private cache; replaced atomically and only after validation.
    const QString dir = cacheDir();
    const QString cached = dir + QStringLiteral("/fup.apk");
    if (!QDir().mkpath(dir)) {
        info.problem = QStringLiteral("cannot create the companion cache");
        return info;
    }
    if (sha256File(cached) != info.sha256) {
        QFile in(shipped);
        QSaveFile out(cached);
        if (!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly)) {
            info.problem = QStringLiteral("cannot write the companion cache");
            return info;
        }
        while (!in.atEnd())
            out.write(in.read(256 * 1024));
        if (!out.commit()) {
            info.problem = QStringLiteral("cannot write the companion cache");
            return info;
        }
    }
    info.path = cached;
    info.size = QFileInfo(cached).size();
    info.valid = true;
    return info;
}

} // namespace

QString sha256File(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return QString();
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&file))
        return QString();
    return QString::fromLatin1(hash.result().toHex());
}

const Info &current()
{
    static const Info info = [] {
        Info loaded = load();
        if (!loaded.valid)
            qWarning() << "companion APK unavailable:" << loaded.problem;
        return loaded;
    }();
    return info;
}

bool isUpdateFor(int installedVersionCode, int sdk)
{
    const Info &info = current();
    return info.valid && installedVersionCode > 0 && info.versionCode > installedVersionCode
           && (sdk <= 0 || info.minSdk <= sdk);
}

QJsonObject updateOffer(int installedVersionCode, int sdk)
{
    QJsonObject offer;
    if (!isUpdateFor(installedVersionCode, sdk))
        return offer;
    const Info &info = current();
    offer.insert("versionCode", info.versionCode);
    offer.insert("versionName", info.versionName);
    offer.insert("size", static_cast<double>(info.size));
    offer.insert("sha256", info.sha256);
    return offer;
}

} // namespace CompanionApk
