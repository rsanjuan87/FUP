#ifndef APK_INSTALLER_H
#define APK_INSTALLER_H

#include <QObject>
#include <QString>
#include <QStringList>

class QProcess;

/// Installs .apk and .aab files on a phone over adb. Plain C++/Qt, no UI: the caller shows the
/// progress and the result.
///
///   .apk  adb -s <serial> install -r -t <file>
///   .aab  bundletool build-apks --mode=universal, then bundletool install-apks (needs bundletool
///         and Java; signed with the debug key when ~/.android/debug.keystore exists)
class ApkInstaller : public QObject
{
    Q_OBJECT
public:
    struct Result {
        bool ok = false;
        QString file;         ///< File name (no folder).
        QString deviceName;
        QString error;        ///< Plain-text reason, already worded for the user. Empty on success.
        QString errorCode;    ///< INSTALL_FAILED_* from adb, or a FUP code ("no_bundletool", "bad_file").
        QString detail;       ///< Full output of the tool that failed (trimmed), for "View details".
    };

    explicit ApkInstaller(QObject *parent = nullptr);

    /// True for a file name FUP can install (.apk or .aab, any case).
    static bool isInstallable(const QString &path);
    static bool isBundle(const QString &path);
    /// Keeps the existing, installable files of `paths`, without duplicates.
    static QStringList filterInstallable(const QStringList &paths);
    /// Path of bundletool (an executable on the PATH or in a usual place); empty when there is none.
    static QString findBundletool();
    /// Maps an adb failure code to a sentence for the user.
    static QString describeFailure(const QString &code, const QString &fallback);

    /// Starts the installation. Several calls run at the same time; `finished` reports each one.
    void install(const QString &adbPath, const QString &serial, const QString &deviceName,
                 const QString &file);

signals:
    /// Which part of the work is running: "push" (sending the file to the phone, percent 0 to 100),
    /// "build" (an .aab being turned into apks) or "install" (the phone installing; percent -1 = busy).
    void progress(const QString &file, const QString &stage, int percent);
    void started(const QString &file, const QString &deviceName);
    void finished(const ApkInstaller::Result &result);

private:
    void installApk(const QString &adbPath, const QString &serial, const QString &deviceName, const QString &file);
    void installBundle(const QString &adbPath, const QString &serial, const QString &deviceName, const QString &file);
    void report(const Result &result);
};

Q_DECLARE_METATYPE(ApkInstaller::Result)

#endif // APK_INSTALLER_H
