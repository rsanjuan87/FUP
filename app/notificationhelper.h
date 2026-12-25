#ifndef NOTIFICATIONHELPER_H
#define NOTIFICATIONHELPER_H

#include <QHash>
#include <QList>
#include <QMetaType>
#include <QObject>
#include <QString>
#include <QSystemTrayIcon>
#include <functional>

#include "otp_detector.h"

class QJsonObject;

/// Parses the notification batches pushed by the phone (POST /notification) and keeps the
/// active ones of one device. Understands contract v1 and v2 payloads.
///
/// Identity of a notification: "<deviceId>/<key>" with the v2 `key`, or the legacy
/// "<deviceId>/legacy:<PKGID>:<NID>" when the phone is v1 (collisions are possible there).
class NotificationHelper : public QObject
{
    Q_OBJECT
public:
    /// Action index of the local "Copy code" button (Android action indexes stay below 1000).
    static constexpr int kOtpCopyActionIndex = 100000;

    struct Action {
        int index = 0;
        QString title;
        bool hasReply = false;
    };

    struct Entry {
        QString identity;   ///< Desktop identity, see above.
        QString key;        ///< Raw phone key (empty for a v1 phone). Send this in commands.
        QString nid;
        QString pkgId;
        QString pkgName;
        QString msg;
        QString otpContext;
        OtpResult otp;      ///< Local detection result; the code lives only in memory.
        QString category;
        QString channel;
        QString icon;       ///< Icon file name sent by the phone (not a path).
        qint64 postTime = 0;
        bool ongoing = false;
        bool persistent = false;
        bool silent = false;
        bool popup = false; ///< Routed to the popup card (the tray message was not shown).
        bool native = false; ///< Routed to the macOS Notification Center (new or changed text).
        bool tray = false;   ///< Shown as a tray message (a click on it cannot tell which one it was).
        QList<Action> actions;
        qint64 seq = 0;     ///< Insertion order, used to bound the memory.
    };

    /// Where a new notification goes. Decided by the device when the notification arrives.
    enum class Route { Popup, Tray, Native, Silent };
    using Router = std::function<Route(bool hasOtp, const QString &pkgId)>;
    void setRouter(Router value) { router = std::move(value); }

    NotificationHelper(QString devId, QSystemTrayIcon *t, QObject *parent = nullptr);

    /// Processes one request body (a JSON array). Malformed elements are skipped.
    void parse(const QString &data, const QString &deviceId);

    /// Copies an active notification by identity. False when it is not active.
    bool find(const QString &identity, Entry *out) const;
    QList<Entry> active() const;

    /// Shows a short message in the tray (plain text).
    void showInfo(const QString &title, const QString &text);

signals:
    /// A notification was posted (isUpdate false) or replaced in place (isUpdate true).
    void notificationPosted(const NotificationHelper::Entry &entry, bool isUpdate);
    void notificationRemoved(const QString &identity);

private:
    void handleElement(const QJsonObject &object, const QString &deviceId);

    QString id;
    Router router;
    QSystemTrayIcon *tray;
    QHash<QString, Entry> notifications;
    qint64 nextSeq = 0;
};

Q_DECLARE_METATYPE(NotificationHelper::Entry)

#endif // NOTIFICATIONHELPER_H
