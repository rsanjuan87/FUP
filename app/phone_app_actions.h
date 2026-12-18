#ifndef PHONE_APP_ACTIONS_H
#define PHONE_APP_ACTIONS_H

#include <QObject>
#include <QString>

/// Housekeeping of one phone app over adb: force stop, clear cache, clear data, uninstall.
/// Plain C++/Qt without UI; the caller asks for confirmation before the destructive ones.
///
///   force stop   adb shell am force-stop <package>
///   clear cache  adb shell pm clear --cache-only <package>   (Android 10 and newer)
///   clear data   adb shell pm clear <package>
///   uninstall    adb shell pm uninstall <package>
class PhoneAppActions : public QObject
{
    Q_OBJECT
public:
    enum class Action { ForceStop, ClearCache, ClearData, Uninstall };

    struct Result {
        bool ok = false;
        Action action = Action::ForceStop;
        QString package;
        QString error;       ///< Reason in plain words; empty on success.
        QString errorCode;   ///< Raw code from the phone (DELETE_FAILED_..., "unsupported"), for details.
    };

    explicit PhoneAppActions(QObject *parent = nullptr);

    /// "force_stop", "clear_cache", "clear_data" or "uninstall" (the strings the menus send).
    static bool parseAction(const QString &name, Action *action);
    /// A plain Android package name: letters, digits, '.' and '_', with at least one '.'.
    static bool isValidPackage(const QString &package);

    void run(const QString &adbPath, const QString &serial, Action action, const QString &package);

signals:
    void finished(const PhoneAppActions::Result &result);
};

Q_DECLARE_METATYPE(PhoneAppActions::Result)

#endif // PHONE_APP_ACTIONS_H
