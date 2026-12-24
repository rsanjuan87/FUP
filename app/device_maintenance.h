#ifndef DEVICE_MAINTENANCE_H
#define DEVICE_MAINTENANCE_H

#include <QObject>
#include <QString>
#include <QStringList>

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
    enum class Action { ClearCache, ClearTmp, WipeEmulator, Reboot, StartEmulator, StopEmulator, KillEmulator };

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

    /// True for a name `emulator -avd` accepts (letters, digits, dot, underscore, dash, space).
    static bool validAvdName(const QString &avd);

    void run(const QString &adbPath, const QString &serial, Action action);
    /// Starts the virtual device `avd` (an emulator that is off); `headless` adds -no-window. Emits finished() with StartEmulator.
    void startEmulator(const QString &avd, bool headless = false);
    /// Names of the virtual devices the SDK knows (`emulator -list-avds`); empty when there is no emulator program.
    static QStringList listAvds();

signals:
    void finished(const DeviceMaintenance::Result &result);

private:
    void clearCache(const QString &adb, const QString &serial);
    void clearTmp(const QString &adb, const QString &serial);
    void wipeEmulator(const QString &adb, const QString &serial);
    void reboot(const QString &adb, const QString &serial);
    void stopEmulator(const QString &adb, const QString &serial, bool force);
};

Q_DECLARE_METATYPE(DeviceMaintenance::Result)

#endif // DEVICE_MAINTENANCE_H
