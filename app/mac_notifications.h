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

    explicit MacNotifications(QObject *parent = nullptr);
    ~MacNotifications() override;

    static bool isSupported();

    enum class Permission { NotDetermined, Allowed, Denied };
    Permission permission() const;
    void refreshPermission(std::function<void(Permission)> callback = {});
    void requestAuthorization(std::function<void(bool)> callback = {});

    /// Delivers (or replaces) a notification. `identity` is the desktop notification identity.
    void post(const QString &identity, const QString &title, const QString &subtitle,
              const QString &body, const QString &threadId, qint64 postTimeMs,
              const QString &iconPath, const QList<Action> &actions, bool silent = false);
    void remove(const QString &identity);

signals:
    void actionReceived(const QString &identity, int actionIndex, const QString &reply);
    void dismissed(const QString &identity);
    void activated(const QString &identity);
    /// The user denied permission (or it is unavailable): the caller should fall back.
    void deliveryFailed(const QString &identity);
    void permissionChanged(bool allowed);

private:
    void postImpl(const QString &identity, const QString &title, const QString &subtitle,
                  const QString &body, const QString &threadId, const QString &iconPath,
                  const QList<Action> &actions, bool silent) const;
    struct Private;
    Private *d = nullptr;
};

#endif // MAC_NOTIFICATIONS_H
