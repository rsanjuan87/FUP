#ifndef CALL_POPUP_H
#define CALL_POPUP_H

#include <QElapsedTimer>
#include <QPointer>
#include <QWidget>

#include "Device.h"
#include "notificationhelper.h"

class Config;
class NotificationStack;
class QLabel;
class QPushButton;
class QTimer;

/// Call panel of one device, pinned at the popup corner. Driven only by Device::callStateChanged;
/// every command carries the callId. All phone-controlled strings are shown as plain text.
class CallPopup : public QWidget
{
    Q_OBJECT
public:
    enum class Mode { Hidden, Ringing, Ongoing, Ended, Missed };

    CallPopup(Device *device, Config *config, NotificationStack *stack, QWidget *parent = nullptr);
    ~CallPopup() override;

    Mode mode() const { return currentMode; }
    /// The device name is shown only when more than one device is connected.
    void setShowDeviceName(bool show);
    /// Text for testing and for the harness: sets the panel without a Device event.
    void showState(Mode mode, const QString &direction, const QString &number,
                   const QString &name, const QString &callId);

signals:
    /// The user wants the permission prompt ("Why?" / "Fix...").
    void permissionPromptRequested();
    /// The missed call card timed out: the entry goes to the normal notification stack.
    void missedCallExpired(const NotificationHelper::Entry &entry);

protected:
    void paintEvent(QPaintEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void changeEvent(QEvent *event) override;

private slots:
    void onCallState(const QString &state, const QString &direction, const QString &number,
                     const QString &displayName, const QString &callId, qint64 timestamp);
    void onChannelChanged(bool up);
    void onScrcpyFailed(const QString &deviceId, const QString &pkgId, const QString &output);
    void onAppClosed(const QString &deviceId, const QString &pkgId);
    void updateTimer();

private:
    enum class UserAction { None, Answer, Reject, Hangup };

    void setMode(Mode mode);
    void refreshTexts();
    void refreshButtons();
    void refreshAvatar();
    void presentPanel();
    void hidePanel();
    void handleIdle();
    void showStatus(const QString &text, bool error, int ms);
    void clearStatus();
    QString elapsedText() const;
    QString displayWho() const;
    QJsonObject callCaps() const;
    bool canAnswer() const;
    QString errorText(const QString &error) const;
    void runCommand(UserAction action);
    void onCommandResult(UserAction action, const Device::CommandResult &result);
    void toggleListen(bool on);
    void startListen();
    void stopListen();
    bool listenEnabled() const;

    QPointer<Device> device;
    Config *config;
    QPointer<NotificationStack> stack;

    Mode currentMode = Mode::Hidden;
    UserAction userAction = UserAction::None;
    QString callId;
    QString direction;
    QString number;
    QString name;
    bool showDevice = false;
    bool offlineIdle = false;
    bool commandPending = false;
    bool permissionDenied = false;
    bool listening = false;
    QElapsedTimer ongoingTimer;
    QElapsedTimer listenTimer;
    qint64 endedSeconds = 0;

    QLabel *avatarLabel = nullptr;
    QLabel *captionLabel = nullptr;
    QLabel *deviceLabel = nullptr;
    QLabel *nameLabel = nullptr;
    QLabel *numberLabel = nullptr;
    QPushButton *whyButton = nullptr;
    QWidget *statusRow = nullptr;
    QLabel *statusLabel = nullptr;
    QPushButton *fixButton = nullptr;
    QPushButton *rejectButton = nullptr;
    QPushButton *answerButton = nullptr;
    QPushButton *hangupButton = nullptr;
    QPushButton *listenButton = nullptr;
    QWidget *buttonRow = nullptr;
    QTimer *clockTimer = nullptr;
    QTimer *closeTimer = nullptr;
    QTimer *graceTimer = nullptr;
    QTimer *statusTimer = nullptr;
    QTimer *unlockTimer = nullptr;
    bool reduced = false;
};

#endif // CALL_POPUP_H
