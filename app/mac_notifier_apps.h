#ifndef MAC_NOTIFIER_APPS_H
#define MAC_NOTIFIER_APPS_H

#include <QHash>
#include <QList>
#include <QObject>
#include <QString>

#include "mac_notifications.h"

/// One small notifier app per (phone, phone app), so the macOS banner carries the icon and the
/// name of the app that raised the notification on the phone. macOS shows the icon of the
/// process that posts, so FUP cannot do it itself: it copies the bundled `fup_notifier` helper
/// into a bundle with that app's icon and talks to it through files (see
/// app/mac_notifier/fup_notifier.m). Plain C++/Qt; the bundle work runs off the UI thread.
///
/// Nothing here opens a port or starts another FUP: the helper only reports back with the
/// single-instance URL fup://notify.
class MacNotifierApps : public QObject
{
    Q_OBJECT
public:
    struct Origin {
        QString deviceId;
        QString pkgId;
        QString label;      ///< Name of the phone app (shown by System Settings > Notifications).
        QString iconFile;   ///< PNG of the phone app icon; no icon means no notifier app.
    };
    struct Message {
        QString identity;
        QString title, subtitle, body, threadId;
        bool silent = false;
        bool sound = true;   ///< play the default notification sound (never for a silent one)
        QList<MacNotifications::Action> actions;
    };
    struct Response {
        QString kind;       ///< "tap", "dismiss", "act" or "denied" (notifications turned off for that app)
        QString identity;
        QString deviceId, pkgId;
        int index = 0;
        QString reply;
        QString bundleId;   ///< "denied": the notifier app that macOS does not let post
        QString label;      ///< "denied": its name
    };

    explicit MacNotifierApps(QObject *parent = nullptr);

    /// Bundle identifier of the running FUP (the helper only reports to a FUP that runs).
    void setFupBundleId(const QString &bundleId) { m_fupBundleId = bundleId; }
    /// True when the helper binary is part of this FUP build.
    bool available() const;
    /// Queues `message` for the notifier app of `origin` (created on first use). Returns false
    /// when that is not possible; the caller then posts the notification itself.
    bool post(const Origin &origin, const Message &message);
    /// True when `identity` was handed to a notifier app.
    bool owns(const QString &identity) const;
    void remove(const QString &identity);
    /// Reads and deletes the responses the notifier apps left in the inbox.
    QList<Response> takeResponses();
    /// Number added to the bundle ids. macOS keeps the notification permission per bundle id, so
    /// a new generation makes every notifier app a new app that is asked about again.
    void setGeneration(int generation) { m_generation = qMax(0, generation); }
    int generation() const { return m_generation; }
    /// Deletes every notifier app and forgets their state. Call setGeneration() first so the next
    /// notification creates them again under new ids.
    void removeAll();

signals:
    /// A notifier app could not be prepared: the caller posts this notification itself.
    void fallback(const MacNotifierApps::Origin &origin, const MacNotifierApps::Message &message);

private:
    struct Slot;
    QString bundleIdFor(const QString &deviceId, const QString &pkgId) const;
    void dispatch(const Slot &slot, const QByteArray &json);
    void bundleReady(const QString &bundleId, bool ok);
    QString m_fupBundleId;
    int m_generation = 0;

    QHash<QString, Slot *> m_slots;            ///< by bundle id
    QHash<QString, QString> m_identityBundle;  ///< notification identity -> bundle id
};

#endif // MAC_NOTIFIER_APPS_H
