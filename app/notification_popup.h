#ifndef NOTIFICATION_POPUP_H
#define NOTIFICATION_POPUP_H

#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QSet>
#include <QWidget>

#include "notificationhelper.h"

class Config;
class Device;
class ElidedTextLabel;
class QLabel;
class QLineEdit;
class QMenu;
class QPropertyAnimation;
class QPushButton;
class QScreen;
class QTimer;
class QToolButton;

/// One popup card of a phone notification. Frameless, always on top, never takes focus
/// (except the reply field, which the user opens on purpose). Everything shown is plain text.
class NotificationCard : public QWidget
{
    Q_OBJECT
public:
    NotificationCard(const NotificationHelper::Entry &entry, const QPixmap &icon,
                     bool reducedMotion, QWidget *parent = nullptr);

    QString identity() const { return currentIdentity; }
    /// Replaces text, icon and actions. An open reply row and its text are kept.
    void updateEntry(const NotificationHelper::Entry &entry, const QPixmap &icon);
    /// Phone connection state: false greys the actions.
    void setOnline(bool online);
    /// The notification was cleared on the phone.
    void markRemoved();
    /// Remaining visible time is capped (queue pressure).
    void setQueuePressure(bool pressure);
    /// Result of a notification action sent from this card.
    void showActionResult(bool ok, const QString &error);
    /// Starts the enter animation and the auto-hide timer.
    void present(const QPoint &target, const QPoint &from);
    void moveTo(const QPoint &target);
    /// Fade out, then emit closed().
    void dismissAnimated();
    /// Gives keyboard focus to the first button (tray item "Show notifications").
    void focusFirst();
    bool isBusy() const;

signals:
    void actionRequested(const QString &identity, int index, const QString &reply);
    void dismissRequested(const QString &identity);
    /// The card itself (not one of its buttons) was clicked: open the phone app of the notification.
    void openRequested(const QString &identity);
    void closed(const QString &identity);
    void sizeChanged();

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void changeEvent(QEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;

private slots:
    void tick();

private:
    bool pressedOnCard = false;
    void rebuildActions();
    void applyEntry(const NotificationHelper::Entry &entry, const QPixmap &icon);
    void openReply(int actionIndex);
    void closeReply();
    void sendReply();
    void showMessage(const QString &text, bool error, int ms);
    void clearMessage();
    void refreshIcons();
    void refreshEnabled();
    void refreshSendEnabled();
    void fitHeight();
    void resetTimer();
    int baseDurationMs() const;
    bool paused() const;
    void pulse();
    void finishClose();
    QString errorText(const QString &error) const;

    QString currentIdentity;
    NotificationHelper::Entry entry;
    bool reduced = false;
    bool online = true;
    bool removed = false;
    bool queuePressure = false;
    bool closing = false;
    bool sending = false;
    int replyActionIndex = -1;
    QString keptReply;
    QElapsedTimer keptReplyAge;

    QLabel *iconLabel = nullptr;
    QLabel *appLabel = nullptr;
    QToolButton *closeButton = nullptr;
    ElidedTextLabel *body = nullptr;
    QLabel *messageIcon = nullptr;
    QLabel *messageLabel = nullptr;
    QWidget *messageRow = nullptr;
    QWidget *buttonRow = nullptr;
    QWidget *replyRow = nullptr;
    QLineEdit *replyEdit = nullptr;
    QToolButton *sendButton = nullptr;
    QList<QPushButton *> actionButtons;
    QToolButton *moreButton = nullptr;
    QTimer *timer = nullptr;
    QTimer *messageTimer = nullptr;
    int remainingMs = 0;
    bool hovered = false;
    bool wasPausedFlag = false;
    qreal pulseAmount = 0;
    // Position and opacity animations are deleted by Qt when they stop (DeleteWhenStopped), so
    // these must be guarded pointers: a raw pointer would dangle after the animation ends.
    QPointer<QPropertyAnimation> posAnimation;
    QPointer<QPropertyAnimation> opacityAnimation;
};

/// Small "+N more" marker after the last card while cards wait in the queue.
class QueueChip : public QWidget
{
    Q_OBJECT
public:
    explicit QueueChip(QWidget *parent = nullptr);
    void setCount(int count);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString text;
};

/// Placement, queue and lifecycle of the cards of all devices. Also positions the call
/// panels (addPinned) above the cards.
class NotificationStack : public QObject
{
    Q_OBJECT
public:
    NotificationStack(Config *config, QObject *parent = nullptr);
    ~NotificationStack() override;

    /// Window whose screen is used when it is visible.
    void setAnchorWindow(QWidget *window) { anchorWindow = window; }

    /// Shows or updates the card of a notification that was routed to the popup.
    void post(Device *device, const NotificationHelper::Entry &entry);
    /// The notification was cleared on the phone.
    void remove(const QString &identity);
    /// Brings the stack forward and focuses the first card.
    void showAll();
    /// Closes every card of a device (device gone).
    void clearDevice(Device *device);

    /// Call panels sit at the corner before the cards. The stack only places them.
    void addPinned(QWidget *panel);
    void removePinned(QWidget *panel);
    void relayout();

    int visibleCount() const { return cards.size(); }
    int queuedCount() const { return queue.size(); }

signals:
    /// A card was clicked: open that phone app (and what the notification opens).
    void openRequested(QString deviceId, QString pkgId, QString key);

private slots:
    void onCardClosed(const QString &identity);
    void sendOpen(const QString &identity);

private:
    struct Queued {
        QPointer<Device> device;
        NotificationHelper::Entry entry;
    };
    struct Visible {
        QPointer<Device> device;
        NotificationCard *card = nullptr;
        NotificationHelper::Entry entry;
    };

    QPixmap iconFor(Device *device, const NotificationHelper::Entry &entry) const;
    void createCard(Device *device, const NotificationHelper::Entry &entry);
    void startActions(Visible &visible);
    void trackDeviceSignals(Device *device);
    void promoteQueued();
    void updatePressure();
    QScreen *targetScreen();
    QPoint hiddenOffset() const;
    bool reduced() const;
    void sendAction(const QString &identity, int index, const QString &reply);
    void sendDismiss(const QString &identity);

    Config *config;
    QPointer<QWidget> anchorWindow;
    QList<Visible> cards;
    QList<Queued> queue;
    QList<QPointer<QWidget>> pinned;
    QueueChip *chip = nullptr;
    QPointer<QScreen> screen;
    QSet<Device *> tracked;
};

#endif // NOTIFICATION_POPUP_H
