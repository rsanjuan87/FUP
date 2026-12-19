#ifndef DEVICE_MAINTENANCE_H
#define DEVICE_MAINTENANCE_H

#include <QObject>
#include <QString>

/// Housekeeping of a whole phone (or emulator) over adb: clear the cache of every app, empty the
/// temporary folder, and wipe an emulator. Plain C++/Qt without UI; the caller asks before the
/// destructive ones.
///
///   cache  adb shell pm trim-caches <huge>          (asks Android to free every app's cache)
///   tmp    adb shell rm -rf /data/local/tmp/*       (the folder adb and FUP push files to)
///   wipe   adb emu kill, then emulator -avd <name> -wipe-data   (emulators only)
class DeviceMaintenance : public QObject
{
    Q_OBJECT
public:
    enum class Action { ClearCache, ClearTmp, WipeEmulator, Reboot };

    struct Result {
        bool ok = false;
        Action action = Action::ClearCache;
        QString message;      ///< What happened, in plain words (also on success: "freed 12 MB").
        QString errorCode;
        QString detail;       ///< Raw output of the tool, for "details".
        qint64 freedKb = -1;  ///< ClearTmp: size removed; -1 unknown.
    };

    explicit DeviceMaintenance(QObject *parent = nullptr);

    /// emulator-5554 and the like (the serial adb gives to the Android emulator).
    static bool isEmulatorSerial(const QString &serial);
    /// Path of the emulator program (ANDROID_SDK_ROOT / ANDROID_HOME, the usual SDK folders, PATH).
    static QString findEmulator();

    void run(const QString &adbPath, const QString &serial, Action action);

signals:
    void finished(const DeviceMaintenance::Result &result);

private:
    void clearCache(const QString &adb, const QString &serial);
    void clearTmp(const QString &adb, const QString &serial);
    void wipeEmulator(const QString &adb, const QString &serial);
    void reboot(const QString &adb, const QString &serial);
};

Q_DECLARE_METATYPE(DeviceMaintenance::Result)

#endif // DEVICE_MAINTENANCE_H
