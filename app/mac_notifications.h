#ifndef MAC_NOTIFICATIONS_H
#define MAC_NOTIFICATIONS_H

#include <QList>
#include <QObject>
#include <QString>
#include <functional>

/// Native macOS notifications with actions and inline reply (UNUserNotificationCenter).
/// On other platforms isSupported() is false and the methods are no-ops. Header is plain C++.
class MacNotifications : public QObject
{
    Q_OBJECT
public:
    struct Action {
        int index = 0;      ///< Original action index of the phone notification.
        QString title;
        bool hasReply = false;
    };

    /// Where a notification came from. With an icon file the banner is posted by a small notifier
    /// app named and iconified like the phone app (see MacNotifierApps), so macOS shows that
    /// app's icon; without one FUP posts it itself.
    struct Origin {
        QString deviceId;
        QString pkgId;
        QString label;
        QString iconFile;
        bool isValid() const { return !deviceId.isEmpty() && !pkgId.isEmpty() && !iconFile.isEmpty(); }
    };

    explicit MacNotifications(QObject *parent = nullptr);
    ~MacNotifications() override;

    static bool isSupported();

    enum class Permission { NotDetermined, Allowed, Denied };
    Permission permission() const;
    /// Whether macOS lets FUP play the notification sound (System Settings > Notifications). Only
    /// known after refreshPermission().
    bool soundAllowed() const;
    /// FUP's own setting: notifications ask macOS to play the default sound (silent ones never do).
    void setSoundEnabled(bool enabled);
    void refreshPermission(std::function<void(Permission)> callback = {});
    void requestAuthorization(std::function<void(bool)> callback = {});

    /// Delivers (or replaces) a notification. `identity` is the desktop notification identity.
    void post(const QString &identity, const QString &title, const QString &subtitle,
              const QString &body, const QString &threadId, qint64 postTimeMs,
              const QString &iconPath, const QList<Action> &actions, bool silent = false,
              const Origin &origin = Origin());
    void remove(const QString &identity);
    /// Notification permission is kept by macOS per app, and every phone app has its own notifier
    /// app. A new generation (kept by the caller) makes macOS ask about all of them again.
    void setNotifierGeneration(int generation);
    /// Deletes the notifier apps and starts the next generation: the next notification of each
    /// phone app asks for permission again.
    void resetNotifierApps(int newGeneration);
    /// Reads what the notifier apps reported (clicks, actions, dismissals) and emits the signals.
    /// Called when fup://notify arrives and once at startup.
    void drainNotifierInbox();

signals:
    void actionReceived(const QString &identity, int actionIndex, const QString &reply);
    void dismissed(const QString &identity);
    void activated(const QString &identity);
    /// macOS does not let the notifier app of a phone app post (the user turned it off). `bundleId`
    /// names it in System Settings > Notifications.
    void notifierDenied(const QString &label, const QString &bundleId);
    /// A notification of a notifier app was clicked: open that app of that phone.
    void appActivated(const QString &deviceId, const QString &pkgId, const QString &identity);
    /// The user denied permission (or it is unavailable): the caller should fall back.
    void deliveryFailed(const QString &identity);
    void permissionChanged(bool allowed);

private:
    void postDirect(const QString &identity, const QString &title, const QString &subtitle,
                    const QString &body, const QString &threadId, qint64 postTimeMs,
                    const QString &iconPath, const QList<Action> &actions, bool silent);
    void postImpl(const QString &identity, const QString &title, const QString &subtitle,
                  const QString &body, const QString &threadId, const QString &iconPath,
                  const QList<Action> &actions, bool silent) const;
    struct Private;
    Private *d = nullptr;
};

#endif // MAC_NOTIFICATIONS_H
