#ifndef COMPANION_APK_H
#define COMPANION_APK_H

#include <QJsonObject>
#include <QString>

/// The Android companion APK shipped with the desktop, validated against its metadata file
/// (`fup.apk.json`: package, versionCode, versionName, minSdk, sha256) and mirrored into a
/// private cache under the application data directory.
namespace CompanionApk {

struct Info {
    bool valid = false;
    int versionCode = 0;
    int minSdk = 0;
    qint64 size = 0;
    QString versionName;
    QString sha256;
    /// The cached copy that is installed or served; empty when invalid.
    QString path;
    /// Why the package is unusable (empty when valid).
    QString problem;
};

/// Validates the shipped APK and refreshes the cache. Done once; later calls reuse the result.
const Info &current();

/// True when a phone with `installedVersionCode` and `sdk` should be offered the cached APK.
/// `sdk` 0 (unknown) skips the minSdk check.
bool isUpdateFor(int installedVersionCode, int sdk);

/// Description sent to the phone in the /hello answer; empty object when there is no update.
QJsonObject updateOffer(int installedVersionCode, int sdk);

/// Lowercase hex SHA-256 of a file; empty when unreadable.
QString sha256File(const QString &path);

} // namespace CompanionApk

#endif // COMPANION_APK_H
