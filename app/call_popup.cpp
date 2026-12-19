#include "call_popup.h"
#include "native_dialogs.h"

#include "Defs.h"
#include "config.h"
#include "notification_popup.h"
#include "popup_style.h"

#include <QAccessible>
#include <QApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QStyleOptionButton>
#include <QTimer>
#include <QVBoxLayout>

namespace {

/// Button with a fixed semantic fill (green / red), white text and a glyph. The glyph and the
/// text always carry the meaning, never the color alone.
class CallButton : public QPushButton
{
public:
    CallButton(popup_style::Role role, popup_style::Glyph glyph, const QString &text,
               QWidget *parent)
        : QPushButton(text, parent), fill(popup_style::semantic(role)), kind(glyph)
    {
        setFixedHeight(popup_style::kCallButtonHeight);
        setMinimumWidth(90);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::PointingHandCursor);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QColor color = fill;
        if (!isEnabled())
            color.setAlphaF(0.4);
        else if (isDown())
            color = color.darker(120);
        else if (underMouse())
            color = color.lighter(110);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        p.setBrush(color);
        p.setPen(QPen(fill.darker(150), 1));
        p.drawRoundedRect(r, 8, 8);
        const QColor white = isEnabled() ? QColor(Qt::white) : QColor(255, 255, 255, 200);
        const QFontMetrics fm(font());
        const int glyphSize = 20;
        const int gap = 8;
        const int textWidth = fm.horizontalAdvance(text());
        const int total = glyphSize + gap + textWidth;
        int x = (width() - total) / 2;
        p.drawPixmap(x, (height() - glyphSize) / 2,
                     popup_style::glyph(kind, white, glyphSize, devicePixelRatioF()));
        p.setPen(white);
        p.drawText(QRect(x + glyphSize + gap, 0, textWidth + 4, height()),
                   Qt::AlignVCenter | Qt::AlignLeft, text());
    }

private:
    QColor fill;
    popup_style::Glyph kind;
};

constexpr int kColumnWidth = popup_style::kCardWidth - 2 * popup_style::kCardPadding
                             - popup_style::kIconSize - 12;

} // namespace

CallPopup::CallPopup(Device *d, Config *c, NotificationStack *s, QWidget *parent)
    : QWidget(parent), device(d), config(c), stack(s)
{
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
#ifdef Q_OS_MAC
    setAttribute(Qt::WA_MacAlwaysShowToolWindow, true);
#endif
    setFixedWidth(popup_style::kCardWidth);
    setFocusPolicy(Qt::NoFocus);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(popup_style::kCardPadding, popup_style::kCardPadding,
                             popup_style::kCardPadding, popup_style::kCardPadding);
    root->setSpacing(8);

    auto *top = new QHBoxLayout();
    top->setSpacing(12);
    avatarLabel = new QLabel(this);
    avatarLabel->setFixedSize(popup_style::kIconSize, popup_style::kIconSize);
    top->addWidget(avatarLabel, 0, Qt::AlignTop);

    auto *column = new QVBoxLayout();
    column->setSpacing(2);
    auto *captionRow = new QHBoxLayout();
    captionLabel = new QLabel(this);
    captionLabel->setTextFormat(Qt::PlainText);
    deviceLabel = new QLabel(this);
    deviceLabel->setTextFormat(Qt::PlainText);
    captionRow->addWidget(captionLabel, 1);
    captionRow->addWidget(deviceLabel, 0);
    column->addLayout(captionRow);

    nameLabel = new QLabel(this);
    nameLabel->setTextFormat(Qt::PlainText);
    QFont nameFont = nameLabel->font();
    nameFont.setPointSizeF(15);
    nameFont.setBold(true);
    nameLabel->setFont(nameFont);
    nameLabel->setFixedWidth(kColumnWidth);
    column->addWidget(nameLabel);

    numberLabel = new QLabel(this);
    numberLabel->setTextFormat(Qt::PlainText);
    numberLabel->setLayoutDirection(Qt::LeftToRight);
    QFont numberFont = numberLabel->font();
    numberFont.setPointSizeF(12);
    numberLabel->setFont(numberFont);
    column->addWidget(numberLabel);

    whyButton = new QPushButton(tr("Why?", "call.why"), this);
    whyButton->setFlat(true);
    whyButton->setCursor(Qt::PointingHandCursor);
    whyButton->setFocusPolicy(Qt::NoFocus);
    whyButton->setStyleSheet(QStringLiteral("QPushButton { padding: 0; border: none; text-align: left; }"));
    QFont linkFont = whyButton->font();
    linkFont.setUnderline(true);
    whyButton->setFont(linkFont);
    whyButton->setMaximumWidth(80);
    column->addWidget(whyButton, 0, Qt::AlignLeft);
    top->addLayout(column, 1);
    root->addLayout(top);

    statusRow = new QWidget(this);
    auto *statusLayout = new QHBoxLayout(statusRow);
    statusLayout->setContentsMargins(0, 0, 0, 0);
    statusLabel = new QLabel(statusRow);
    statusLabel->setTextFormat(Qt::PlainText);
    statusLabel->setWordWrap(true);
    QFont statusFont = statusLabel->font();
    statusFont.setPixelSize(12);
    statusLabel->setFont(statusFont);
    statusLayout->addWidget(statusLabel, 1);
    statusRow->hide();
    root->addWidget(statusRow);

    buttonRow = new QWidget(this);
    auto *buttons = new QHBoxLayout(buttonRow);
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->setSpacing(12);
    rejectButton = new CallButton(popup_style::Role::Reject, popup_style::Glyph::Reject,
                                  tr("Reject", "call.reject"), buttonRow);
    answerButton = new CallButton(popup_style::Role::Answer, popup_style::Glyph::Answer,
                                  tr("Answer", "call.answer"), buttonRow);
    hangupButton = new CallButton(popup_style::Role::HangUp, popup_style::Glyph::HangUp,
                                  tr("Hang up", "call.hangup"), buttonRow);
    listenButton = new QPushButton(tr("Listen (experimental)", "call.listen"), buttonRow);
    listenButton->setCheckable(true);
    listenButton->setFocusPolicy(Qt::NoFocus);
    listenButton->setFixedHeight(popup_style::kCallButtonHeight);
    listenButton->setToolTip(tr("Plays the call audio from the phone on this computer. You can hear the call, but the other person cannot hear you. It may stay silent on some phones.",
                                "call.listen.tooltip"));
    buttons->addWidget(rejectButton);
    buttons->addWidget(answerButton);
    buttons->addWidget(hangupButton);
    buttons->addWidget(listenButton);
    fixButton = new QPushButton(tr("Fix...", "call.perm.fix"), buttonRow);
    fixButton->setFocusPolicy(Qt::NoFocus);
    fixButton->setFixedHeight(popup_style::kCallButtonHeight);
    fixButton->hide();
    buttons->addWidget(fixButton);
    root->addWidget(buttonRow);

    clockTimer = new QTimer(this);
    clockTimer->setInterval(1000);
    connect(clockTimer, &QTimer::timeout, this, &CallPopup::updateTimer);
    closeTimer = new QTimer(this);
    closeTimer->setSingleShot(true);
    graceTimer = new QTimer(this);
    graceTimer->setSingleShot(true);
    connect(graceTimer, &QTimer::timeout, this, [this]() {
        offlineIdle = false;
        handleIdle();
    });
    statusTimer = new QTimer(this);
    statusTimer->setSingleShot(true);
    connect(statusTimer, &QTimer::timeout, this, &CallPopup::clearStatus);
    unlockTimer = new QTimer(this);
    unlockTimer->setSingleShot(true);
    connect(unlockTimer, &QTimer::timeout, this, [this]() {
        commandPending = false;
        userAction = UserAction::None;
        refreshButtons();
    });

    connect(rejectButton, &QPushButton::clicked, this, [this]() { runCommand(UserAction::Reject); });
    connect(answerButton, &QPushButton::clicked, this, [this]() { runCommand(UserAction::Answer); });
    connect(hangupButton, &QPushButton::clicked, this, [this]() { runCommand(UserAction::Hangup); });
    connect(listenButton, &QPushButton::clicked, this, &CallPopup::toggleListen);
    connect(whyButton, &QPushButton::clicked, this, &CallPopup::permissionPromptRequested);
    connect(fixButton, &QPushButton::clicked, this, &CallPopup::permissionPromptRequested);

    if (device) {
        connect(device.data(), &Device::callStateChanged, this, &CallPopup::onCallState);
        connect(device.data(), &Device::commandChannelChanged, this, &CallPopup::onChannelChanged);
        connect(device.data(), &Device::helloReceived, this, [this]() {
            refreshTexts();
            refreshButtons();
        });
        connect(device.data(), &Device::scrcpyFailed, this, &CallPopup::onScrcpyFailed);
        connect(device.data(), &Device::appClosed, this, &CallPopup::onAppClosed);
    }
    refreshAvatar();
}

CallPopup::~CallPopup()
{
    if (stack)
        stack->removePinned(this);
}

void CallPopup::setShowDeviceName(bool show)
{
    showDevice = show;
    refreshTexts();
}

QJsonObject CallPopup::callCaps() const
{
    if (!device)
        return QJsonObject();
    return device->phoneCapabilities().value("calls").toObject();
}

bool CallPopup::canAnswer() const
{
    return callCaps().value("answer").toBool(false);
}

bool CallPopup::listenEnabled() const
{
    // Call audio and microphone are forwarded by default; the setting still allows opting out.
    return config->uiSetting("calls/listenExperimental", true).toBool();
}

QString CallPopup::displayWho() const
{
    if (!name.isEmpty())
        return name;
    if (!number.isEmpty())
        return number;
    return callCaps().value("number").toBool(false) ? tr("Hidden number", "call.hidden")
                                                    : tr("Unknown caller", "call.unknown");
}

QString CallPopup::elapsedText() const
{
    const qint64 seconds = ongoingTimer.isValid() ? ongoingTimer.elapsed() / 1000 : 0;
    const qint64 minutes = seconds / 60;
    return QStringLiteral("%1:%2").arg(minutes, 2, 10, QLatin1Char('0'))
        .arg(seconds % 60, 2, 10, QLatin1Char('0'));
}

void CallPopup::refreshAvatar()
{
    avatarLabel->setPixmap(popup_style::avatar(name, palette(), popup_style::kIconSize,
                                               devicePixelRatioF()));
}

void CallPopup::refreshTexts()
{
    const bool outgoing = direction == QLatin1String("outgoing");
    QString caption;
    switch (currentMode) {
    case Mode::Ringing:
        caption = tr("Incoming call", "call.incoming");
        break;
    case Mode::Ongoing:
        caption = (outgoing ? tr("Outgoing call", "call.outgoing") : tr("Call in progress", "call.ongoing"))
                  + QStringLiteral("  ") + elapsedText();
        break;
    case Mode::Ended: {
        const qint64 m = endedSeconds / 60;
        const QString t = QStringLiteral("%1:%2").arg(m, 2, 10, QLatin1Char('0'))
                              .arg(endedSeconds % 60, 2, 10, QLatin1Char('0'));
        caption = tr("Call ended - %1", "call.ended").arg(t);
        break;
    }
    case Mode::Missed:
        caption = tr("Missed call", "call.missed");
        break;
    case Mode::Hidden:
        break;
    }
    captionLabel->setText(caption);
    QPalette secondary = palette();
    secondary.setColor(QPalette::WindowText, popup_style::secondaryText(palette()));
    captionLabel->setPalette(secondary);
    deviceLabel->setPalette(secondary);
    numberLabel->setPalette(secondary);
    statusLabel->setPalette(palette());

    deviceLabel->setVisible(showDevice && device);
    if (showDevice && device) {
        deviceLabel->setText(tr("on %1", "call.on_device")
                                 .arg(popup_style::sanitizePlain(device->model(), 40)));
    }

    const QString who = popup_style::sanitizePlain(displayWho(), 128);
    nameLabel->setText(QFontMetrics(nameLabel->font()).elidedText(who, Qt::ElideRight,
                                                                  kColumnWidth));
    const bool showNumber = !name.isEmpty() && !number.isEmpty();
    numberLabel->setVisible(showNumber);
    numberLabel->setText(popup_style::sanitizePlain(number, 64));
    // "Why?" only when the number is missing because READ_CALL_LOG was not granted.
    const bool unknownBecausePermission = name.isEmpty() && number.isEmpty()
                                          && !callCaps().value("number").toBool(false);
    whyButton->setVisible(unknownBecausePermission && (currentMode == Mode::Ringing
                                                       || currentMode == Mode::Ongoing));
    setAccessibleName(caption + QStringLiteral(": ") + who);
    refreshAvatar();
}

void CallPopup::refreshButtons()
{
    const bool online = device && device->commandChannelUp();
    const bool answerOk = canAnswer();
    const bool enabled = online && answerOk && !commandPending;
    const QString offlineTip = tr("The phone connection is down. Call controls return when it reconnects.",
                                  "call.offline.tooltip");
    const QString permTip = tr("Answering from the computer needs the Answer calls permission.",
                               "call.perm.answer.tooltip");
    const QString tip = !online ? offlineTip : (!answerOk ? permTip : QString());

    const bool ringing = currentMode == Mode::Ringing;
    const bool ongoing = currentMode == Mode::Ongoing;
    buttonRow->setVisible(ringing || ongoing);
    rejectButton->setVisible(ringing);
    answerButton->setVisible(ringing);
    hangupButton->setVisible(ongoing);
    listenButton->setVisible(ongoing && listenEnabled());
    for (QPushButton *b : {rejectButton, answerButton, hangupButton}) {
        b->setEnabled(enabled);
        b->setToolTip(tip);
    }
    listenButton->setEnabled(online);
    fixButton->setVisible((!answerOk || permissionDenied) && (ringing || ongoing));
}

void CallPopup::showStatus(const QString &text, bool error, int ms)
{
    statusLabel->setText(popup_style::sanitizePlain(text, 300));
    QPalette p = palette();
    if (!error)
        p.setColor(QPalette::WindowText, popup_style::secondaryText(palette()));
    statusLabel->setPalette(p);
    statusRow->show();
    refreshButtons();
    statusTimer->stop();
    if (ms > 0)
        statusTimer->start(ms);
    layout()->activate();
    adjustSize();
    if (stack)
        stack->relayout();
}

void CallPopup::clearStatus()
{
    statusRow->hide();
    layout()->activate();
    adjustSize();
    if (stack)
        stack->relayout();
}

void CallPopup::setMode(Mode mode)
{
    currentMode = mode;
    refreshTexts();
    refreshButtons();
    layout()->activate();
    adjustSize();
}

void CallPopup::presentPanel()
{
    layout()->activate();
    adjustSize();
    setProperty("popupPending", true);
    if (stack)
        stack->addPinned(this);
    if (!isVisible())
        show();
    setProperty("popupPending", false);
    if (stack)
        stack->relayout();
    QAccessibleEvent alert(this, QAccessible::Alert);
    QAccessible::updateAccessibility(&alert);
}

void CallPopup::hidePanel()
{
    closeTimer->stop();
    clockTimer->stop();
    graceTimer->stop();
    statusTimer->stop();
    unlockTimer->stop();
    if (listening)
        stopListen();
    statusRow->hide();
    commandPending = false;
    userAction = UserAction::None;
    offlineIdle = false;
    currentMode = Mode::Hidden;
    hide();
    if (stack)
        stack->removePinned(this);
}

void CallPopup::showState(Mode mode, const QString &dir, const QString &num, const QString &displayName,
                          const QString &id)
{
    direction = dir;
    number = num;
    name = displayName;
    callId = id;
    if (mode == Mode::Ongoing)
        ongoingTimer.start();
    setMode(mode);
    if (mode == Mode::Hidden)
        hidePanel();
    else
        presentPanel();
}

void CallPopup::onCallState(const QString &state, const QString &dir, const QString &num,
                            const QString &displayName, const QString &id, qint64)
{
    if (!config->uiSetting("calls/enabled", true).toBool())
        return;
    // Calls switched off for this device: no panel, no call audio. A panel that is already up
    // (setting changed mid-call) is closed.
    if (device && !config->callsEnabled(device->id())) {
        if (currentMode != Mode::Hidden)
            hidePanel();
        return;
    }
    // Any event after a reconnect is the snapshot: it decides.
    graceTimer->stop();
    offlineIdle = false;

    if (state == QLatin1String("idle")) {
        if (currentMode == Mode::Hidden || currentMode == Mode::Ended || currentMode == Mode::Missed)
            return;
        if (device && !device->commandChannelUp()) {
            // The connection dropped: the panel stays and keeps counting.
            offlineIdle = true;
            refreshButtons();
            return;
        }
        handleIdle();
        return;
    }

    const bool newCall = currentMode == Mode::Hidden || currentMode == Mode::Ended
                         || currentMode == Mode::Missed || (!id.isEmpty() && id != callId);
    if (newCall) {
        closeTimer->stop();
        userAction = UserAction::None;
        commandPending = false;
        permissionDenied = false;
        direction = dir;
        callId = id;
        number = num;
        name = displayName;
    } else {
        if (!num.isEmpty())
            number = num;
        if (!displayName.isEmpty())
            name = displayName;
        if (dir != QLatin1String("unknown"))
            direction = dir;
        if (!id.isEmpty())
            callId = id;
    }

    const bool outgoing = direction == QLatin1String("outgoing");
    if (state == QLatin1String("ringing") && !outgoing) {
        setMode(Mode::Ringing);
        presentPanel();
        return;
    }
    // offhook, or an outgoing call that is dialing: straight to the ongoing panel.
    if (currentMode != Mode::Ongoing)
        ongoingTimer.start();
    unlockTimer->stop();
    commandPending = false;
    userAction = UserAction::None;
    setMode(Mode::Ongoing);
    clockTimer->start();
    clearStatus();
    presentPanel();
    // Forward call audio and microphone by default as soon as the call is ongoing.
    if (listenEnabled() && !listening && device != nullptr && !device->callListenRunning())
        startListen();
}

void CallPopup::handleIdle()
{
    clockTimer->stop();
    unlockTimer->stop();
    commandPending = false;
    if (listening)
        stopListen();
    if (currentMode == Mode::Ongoing) {
        endedSeconds = ongoingTimer.isValid() ? ongoingTimer.elapsed() / 1000 : 0;
        setMode(Mode::Ended);
        clearStatus();
        presentPanel();
        closeTimer->disconnect(this);
        connect(closeTimer, &QTimer::timeout, this, &CallPopup::hidePanel);
        closeTimer->start(3000);
    } else if (currentMode == Mode::Ringing) {
        if (userAction == UserAction::Reject || userAction == UserAction::Answer) {
            hidePanel();
            return;
        }
        setMode(Mode::Missed);
        clearStatus();
        presentPanel();
        closeTimer->disconnect(this);
        connect(closeTimer, &QTimer::timeout, this, [this]() {
            // The missed call continues as a plain notification entry in the normal stack.
            NotificationHelper::Entry entry;
            const QString deviceId = device ? device->id() : QString();
            entry.identity = deviceId + QStringLiteral("/call-missed:") + callId
                             + QString::number(QDateTime::currentMSecsSinceEpoch());
            entry.pkgId = QStringLiteral("call");
            entry.pkgName = tr("Missed call", "call.missed");
            entry.msg = tr("Missed call from %1", "call.missed.from")
                            .arg(popup_style::sanitizePlain(displayWho(), 128));
            entry.popup = true;
            entry.postTime = QDateTime::currentMSecsSinceEpoch();
            hidePanel();
            emit missedCallExpired(entry);
        });
        closeTimer->start(10000);
    }
}

void CallPopup::onChannelChanged(bool up)
{
    refreshButtons();
    if (up && offlineIdle) {
        // Wait for the snapshot of the phone; no snapshot means the call is over.
        graceTimer->start(3000);
    }
}

void CallPopup::updateTimer()
{
    if (currentMode == Mode::Ongoing)
        refreshTexts();
}

QString CallPopup::errorText(const QString &error) const
{
    if (error == QLatin1String("permission_denied"))
        return tr("Android did not allow this. Grant the call permissions.", "call.err.permission_denied");
    if (error == QLatin1String("not_found"))
        return tr("The call already ended.", "call.err.not_found");
    if (error == QLatin1String("unsupported"))
        return tr("This Android version cannot do that from the computer.", "call.err.unsupported");
    if (error == QLatin1String("rate_limited"))
        return tr("Too many requests. Wait a moment.", "call.err.rate_limited");
    if (error == QLatin1String("timeout"))
        return tr("The phone did not respond.", "call.err.timeout");
    if (error == QLatin1String("not_connected") || error == QLatin1String("closed"))
        return tr("The phone connection is down. Call controls return when it reconnects.",
                  "call.offline.tooltip");
    return tr("Android refused the request.", "call.err.send_failed");
}

void CallPopup::runCommand(UserAction action)
{
    if (!device || commandPending || callId.isEmpty())
        return;
    userAction = action;
    commandPending = true;
    clearStatus();
    refreshButtons();
    QPointer<CallPopup> self(this);
    const auto callback = [self, action](const Device::CommandResult &result) {
        if (!self.isNull())
            self->onCommandResult(action, result);
    };
    switch (action) {
    case UserAction::Answer:
        device->answerCall(callId, callback);
        break;
    case UserAction::Reject:
        device->rejectCall(callId, callback);
        break;
    case UserAction::Hangup:
        device->hangupCall(callId, callback);
        break;
    case UserAction::None:
        break;
    }
}

void CallPopup::onCommandResult(UserAction action, const Device::CommandResult &result)
{
    if (currentMode != Mode::Ringing && currentMode != Mode::Ongoing)
        return;
    if (result.ok) {
        if (action == UserAction::Reject) {
            hidePanel();
            return;
        }
        // Answer and hang up: the state event moves the panel. Unlock if it never comes.
        unlockTimer->start(4000);
        return;
    }
    commandPending = false;
    userAction = UserAction::None;
    refreshButtons();
    if (result.error == QLatin1String("permission_denied")) {
        permissionDenied = true;
        refreshButtons();
    }
    showStatus(errorText(result.error), true, 6000);
    if (result.error == QLatin1String("not_found"))
        QTimer::singleShot(1000, this, [this]() { handleIdle(); });
}

// ---- Listen (experimental) ----

void CallPopup::toggleListen(bool on)
{
    static bool confirmedThisRun = false;
    if (!on) {
        stopListen();
        return;
    }
    if (confirmedThisRun) {
        startListen();
        return;
    }
    // Keep the toggle off until the user accepts. Non blocking: no nested event loop.
    listenButton->setChecked(false);
    auto *box = new QMessageBox(QMessageBox::Warning, tr("Listen (experimental)", "call.listen"),
                                tr("Only listen when everyone on the call knows. Listening to a call can be restricted by law.",
                                   "call.listen.confirm"),
                                QMessageBox::Ok | QMessageBox::Cancel);
    box->setTextFormat(Qt::PlainText);
    box->setAttribute(Qt::WA_DeleteOnClose);
    QPointer<CallPopup> self(this);
    // QMessageBox never emits accepted() for Ok (result is QMessageBox::Ok); use finished().
    connect(box, &QDialog::finished, this, [self](int result) {
        if (self.isNull() || result != QMessageBox::Ok)
            return;
        confirmedThisRun = true;
        self->listenButton->setChecked(true);
        self->startListen();
    });
    native_dialogs::open(box);
}

void CallPopup::startListen()
{
    if (!device || currentMode != Mode::Ongoing)
        return;
    listening = true;
    listenTimer.start();
    device->startCallListen();
    listenButton->setChecked(true);
    showStatus(tr("Listening. You cannot speak.", "call.listen.on"), false, 0);
}

void CallPopup::stopListen()
{
    const bool wasListening = listening;
    listening = false;
    listenButton->setChecked(false);
    if (device && device->callListenRunning())
        device->stopCallListen();
    if (wasListening && statusRow->isVisible())
        clearStatus();
}

void CallPopup::onScrcpyFailed(const QString &deviceId, const QString &pkgId, const QString &)
{
    if (!device || deviceId != device->id() || pkgId != Defs::ActionCallAudio || !listening)
        return;
    listening = false;
    listenButton->setChecked(false);
    showStatus(tr("Could not capture call audio on this phone.", "call.listen.fail"), true, 6000);
}

void CallPopup::onAppClosed(const QString &deviceId, const QString &pkgId)
{
    if (!device || deviceId != device->id() || pkgId != Defs::ActionCallAudio || !listening)
        return;
    listening = false;
    listenButton->setChecked(false);
    // An exit within 3 s means the capture never worked on this phone.
    if (listenTimer.isValid() && listenTimer.elapsed() < 3000)
        showStatus(tr("Could not capture call audio on this phone.", "call.listen.fail"), true, 6000);
    else
        clearStatus();
}

void CallPopup::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        if (currentMode == Mode::Ringing && answerButton->isEnabled())
            runCommand(UserAction::Answer);
        else if (currentMode == Mode::Ongoing && hangupButton->isEnabled())
            runCommand(UserAction::Hangup);
        event->accept();
        return;
    }
    // Esc does nothing: a call is never dismissed by accident.
    if (event->key() == Qt::Key_Escape) {
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void CallPopup::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange) {
        refreshTexts();
        update();
    }
}

void CallPopup::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF rect = QRectF(this->rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath path;
    path.addRoundedRect(rect, popup_style::kCardRadius, popup_style::kCardRadius);
    p.fillPath(path, popup_style::cardFill(palette()));
    p.setPen(QPen(popup_style::cardBorder(palette()), 1));
    p.drawPath(path);
}
