#include "notification_popup.h"

#include "Defs.h"
#include "Device.h"
#include "config.h"
#include "elided_text_label.h"
#include "popup_style.h"

#include <algorithm>
#include <QAccessible>
#include <QApplication>
#include <QClipboard>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QScreen>
#include <QTimer>
#include <QWindow>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVariantAnimation>

namespace {

constexpr int kButtonSpacing = 6;
constexpr int kColumnWidth = popup_style::kCardWidth - 2 * popup_style::kCardPadding
                             - popup_style::kIconSize - 12;
constexpr int kTickMs = 100;
constexpr int kMaxReplyLength = 4096;

Qt::WindowFlags popupFlags()
{
    return Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
    ;
}

void prepareWindow(QWidget *w)
{
    w->setWindowFlags(popupFlags());
    w->setAttribute(Qt::WA_ShowWithoutActivating, true);
    w->setAttribute(Qt::WA_TranslucentBackground, true);
#ifdef Q_OS_MAC
    w->setAttribute(Qt::WA_MacAlwaysShowToolWindow, true);
#endif
}

bool sameActions(const QList<NotificationHelper::Action> &a, const QList<NotificationHelper::Action> &b)
{
    if (a.size() != b.size())
        return false;
    for (int i = 0; i < a.size(); ++i) {
        if (a.at(i).index != b.at(i).index || a.at(i).title != b.at(i).title
            || a.at(i).hasReply != b.at(i).hasReply)
            return false;
    }
    return true;
}

QString mnemonicSafe(const QString &text)
{
    QString out = text;
    out.replace(QLatin1Char('&'), QLatin1String("&&"));
    return out;
}

QToolButton *makeGlyphButton(QWidget *parent, popup_style::Glyph glyph, const QString &tip,
                             int hit, int glyphSize)
{
    auto *button = new QToolButton(parent);
    button->setAutoRaise(true);
    button->setFocusPolicy(Qt::NoFocus);
    button->setFixedSize(hit, hit);
    button->setIconSize(QSize(glyphSize, glyphSize));
    button->setToolTip(tip);
    button->setAccessibleName(tip);
    button->setProperty("glyph", static_cast<int>(glyph));
    return button;
}

} // namespace

// ---------------------------------------------------------------------------------------------
// NotificationCard
// ---------------------------------------------------------------------------------------------

NotificationCard::NotificationCard(const NotificationHelper::Entry &e, const QPixmap &icon,
                                   bool reducedMotion, QWidget *parent)
    : QWidget(parent), reduced(reducedMotion)
{
    prepareWindow(this);
    setFocusPolicy(Qt::NoFocus);
    setFixedWidth(popup_style::kCardWidth);
    setLayoutDirection(Qt::LayoutDirectionAuto);

    auto *root = new QHBoxLayout(this);
    root->setContentsMargins(popup_style::kCardPadding, popup_style::kCardPadding,
                             popup_style::kCardPadding, popup_style::kCardPadding);
    root->setSpacing(12);

    iconLabel = new QLabel(this);
    iconLabel->setFixedSize(popup_style::kIconSize, popup_style::kIconSize);
    iconLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    root->addWidget(iconLabel, 0, Qt::AlignTop);

    auto *column = new QVBoxLayout();
    column->setSpacing(4);
    column->setContentsMargins(0, 0, 0, 0);
    root->addLayout(column, 1);

    auto *head = new QHBoxLayout();
    head->setSpacing(4);
    head->setContentsMargins(0, 0, 0, 0);
    appLabel = new QLabel(this);
    appLabel->setTextFormat(Qt::PlainText);
    appLabel->setFixedWidth(kColumnWidth - 28 - 4);
    QFont headFont = appLabel->font();
    headFont.setPointSizeF(11);
    appLabel->setFont(headFont);
    head->addWidget(appLabel);
    closeButton = makeGlyphButton(this, popup_style::Glyph::Close, tr("Dismiss", "notif.dismiss"),
                                  28, 12);
    head->addWidget(closeButton, 0, Qt::AlignTop);
    column->addLayout(head);

    body = new ElidedTextLabel(this);
    body->setMaxLines(4);
    body->setMaxChars(1000);
    body->setTextWidth(kColumnWidth);
    column->addWidget(body);

    messageRow = new QWidget(this);
    auto *messageLayout = new QHBoxLayout(messageRow);
    messageLayout->setContentsMargins(0, 0, 0, 0);
    messageLayout->setSpacing(6);
    messageIcon = new QLabel(messageRow);
    messageIcon->setFixedSize(14, 14);
    messageLabel = new QLabel(messageRow);
    messageLabel->setTextFormat(Qt::PlainText);
    messageLabel->setWordWrap(true);
    messageLabel->setFixedWidth(kColumnWidth - 20);
    QFont messageFont = messageLabel->font();
    messageFont.setPixelSize(12);
    messageLabel->setFont(messageFont);
    messageLayout->addWidget(messageIcon, 0, Qt::AlignTop);
    messageLayout->addWidget(messageLabel, 1);
    messageRow->hide();
    column->addWidget(messageRow);

    buttonRow = new QWidget(this);
    auto *buttons = new QHBoxLayout(buttonRow);
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->setSpacing(kButtonSpacing);
    column->addWidget(buttonRow);

    replyRow = new QWidget(this);
    auto *replyLayout = new QHBoxLayout(replyRow);
    replyLayout->setContentsMargins(0, 0, 0, 0);
    replyLayout->setSpacing(kButtonSpacing);
    replyEdit = new QLineEdit(replyRow);
    replyEdit->setFixedHeight(popup_style::kButtonHeight);
    replyEdit->setMaxLength(kMaxReplyLength);
    replyEdit->setPlaceholderText(tr("Type a reply", "notif.reply.placeholder"));
    replyEdit->setFocusPolicy(Qt::ClickFocus);
    replyEdit->setAccessibleName(tr("Type a reply", "notif.reply.placeholder"));
    sendButton = makeGlyphButton(replyRow, popup_style::Glyph::Send,
                                 tr("Send", "notif.reply.send"), popup_style::kButtonHeight, 14);
    sendButton->setAutoRaise(false);
    replyLayout->addWidget(replyEdit, 1);
    replyLayout->addWidget(sendButton);
    replyRow->hide();
    column->addWidget(replyRow);

    timer = new QTimer(this);
    timer->setInterval(kTickMs);
    connect(timer, &QTimer::timeout, this, &NotificationCard::tick);
    messageTimer = new QTimer(this);
    messageTimer->setSingleShot(true);
    connect(messageTimer, &QTimer::timeout, this, &NotificationCard::clearMessage);

    connect(closeButton, &QToolButton::clicked, this, [this]() {
        emit dismissRequested(currentIdentity);
        dismissAnimated();
    });
    // returnPressed (not key events) so an IME composition Enter is not taken.
    connect(replyEdit, &QLineEdit::returnPressed, this, &NotificationCard::sendReply);
    connect(sendButton, &QToolButton::clicked, this, &NotificationCard::sendReply);

    connect(replyEdit, &QLineEdit::textChanged, this, [this]() { refreshSendEnabled(); });

    applyEntry(e, icon);
    remainingMs = baseDurationMs();
    refreshIcons();
    // The stack reads height() before present(): size the card now so it is placed correctly.
    fitHeight();
}

void NotificationCard::applyEntry(const NotificationHelper::Entry &e, const QPixmap &icon)
{
    entry = e;
    currentIdentity = e.identity;
    const QString app = e.pkgName.isEmpty() ? e.pkgId : e.pkgName;
    const QString appClean = popup_style::sanitizePlain(app, 128).replace(QLatin1Char('\n'), QLatin1Char(' '));
    appLabel->setText(QFontMetrics(appLabel->font()).elidedText(appClean, Qt::ElideRight,
                                                                appLabel->width()));
    body->setText(e.msg);
    setAccessibleName(appClean + QStringLiteral(": ") + body->text());
    iconLabel->setPixmap(popup_style::roundedPixmap(icon, popup_style::kIconSize, 8,
                                                    devicePixelRatioF()));
    rebuildActions();
}

void NotificationCard::rebuildActions()
{
    auto *layout = qobject_cast<QHBoxLayout *>(buttonRow->layout());
    while (QLayoutItem *item = layout->takeAt(0)) {
        if (QWidget *w = item->widget())
            w->deleteLater();
        delete item;
    }
    actionButtons.clear();
    moreButton = nullptr;

    const int count = entry.actions.size();
    const bool hasOtp = entry.otp.confidence != OtpConfidence::Low && !entry.otp.code.isEmpty();
    buttonRow->setVisible(count > 0 || hasOtp);
    if (count == 0 && !hasOtp)
        return;

    // A local Copy button (detected one-time code) takes the first slot of the row.
    int copyWidth = 0;
    if (hasOtp) {
        copyWidth = 72;
        auto *copy = new QPushButton(tr("Copy", "otp.copy"), buttonRow);
        copy->setFocusPolicy(Qt::NoFocus);
        copy->setFixedHeight(popup_style::kButtonHeight);
        copy->setFixedWidth(copyWidth);
        copy->setAccessibleName(tr("Copy code", "otp.copy.accessible"));
        connect(copy, &QPushButton::clicked, this, [this]() {
            QGuiApplication::clipboard()->setText(entry.otp.code);
            const bool ok = QGuiApplication::clipboard()->text() == entry.otp.code;
            showMessage(ok ? tr("Copied", "otp.copied") : tr("Could not copy", "otp.copy_failed"),
                        !ok, 1500);
        });
        layout->addWidget(copy);
        copy->show();
        copyWidth += kButtonSpacing;
    }

    const int maxInline = hasOtp ? 2 : 3;
    const int inline_ = qMin(count, maxInline);
    const bool overflow = count > maxInline;
    const int available = kColumnWidth - copyWidth - (overflow ? 28 + kButtonSpacing : 0)
                          - kButtonSpacing * qMax(0, inline_ - 1);
    // Natural widths (text + padding, at least 72). When they do not fit, the longest buttons
    // give up space first (water filling) and their text is elided in the middle.
    const QFontMetrics fontMetrics(QPushButton().font());
    QList<int> widths;
    for (int i = 0; i < inline_; ++i) {
        const QString title = popup_style::sanitizePlain(entry.actions.at(i).title, 64)
                                  .replace(QLatin1Char('\n'), QLatin1Char(' '));
        widths.append(qMax(72, fontMetrics.horizontalAdvance(title) + 28));
    }
    int total = 0;
    for (int w : qAsConst(widths))
        total += w;
    if (total > available) {
        int remaining = available;
        QList<int> order;
        for (int i = 0; i < inline_; ++i)
            order.append(i);
        std::sort(order.begin(), order.end(), [&](int a, int b) { return widths[a] < widths[b]; });
        for (int k = 0; k < order.size(); ++k) {
            const int share = remaining / (order.size() - k);
            const int i = order.at(k);
            widths[i] = qMin(widths[i], share);
            remaining -= widths[i];
        }
    }
    for (int i = 0; i < inline_; ++i) {
        const int maxWidth = widths.at(i);
        const NotificationHelper::Action &action = entry.actions.at(i);
        const QString title = popup_style::sanitizePlain(action.title, 64)
                                  .replace(QLatin1Char('\n'), QLatin1Char(' '));
        auto *button = new QPushButton(buttonRow);
        button->setFocusPolicy(Qt::NoFocus);
        button->setFixedHeight(popup_style::kButtonHeight);
        button->setFixedWidth(maxWidth);
        const QFontMetrics metrics(button->font());
        button->setText(mnemonicSafe(metrics.elidedText(title, Qt::ElideMiddle, maxWidth - 20)));
        button->setAccessibleName(title);
        const int index = action.index;
        const bool hasReply = action.hasReply;
        connect(button, &QPushButton::clicked, this, [this, index, hasReply]() {
            if (hasReply) {
                openReply(index);
            } else {
                showMessage(tr("Working...", "notif.working"), false, 0);
                for (QPushButton *b : qAsConst(actionButtons))
                    b->setEnabled(false);
                emit actionRequested(currentIdentity, index, QString());
            }
        });
        layout->addWidget(button);
        button->show();  // children added to a shown parent stay hidden until shown; sizes need them
        actionButtons.append(button);
    }
    if (overflow) {
        moreButton = makeGlyphButton(buttonRow, popup_style::Glyph::More,
                                     tr("More actions", "notif.more"), 28, 16);
        moreButton->setAutoRaise(false);
        auto *menu = new QMenu(moreButton);
        for (int i = inline_; i < count; ++i) {
            const NotificationHelper::Action &action = entry.actions.at(i);
            const QString title = popup_style::sanitizePlain(action.title, 64)
                                      .replace(QLatin1Char('\n'), QLatin1Char(' '));
            QAction *a = menu->addAction(mnemonicSafe(title));
            const int index = action.index;
            const bool hasReply = action.hasReply;
            connect(a, &QAction::triggered, this, [this, index, hasReply]() {
                if (hasReply) {
                    openReply(index);
                } else {
                    showMessage(tr("Working...", "notif.working"), false, 0);
                    emit actionRequested(currentIdentity, index, QString());
                }
            });
        }
        QToolButton *more = moreButton;
        connect(more, &QToolButton::clicked, this, [more, menu]() {
            menu->popup(more->mapToGlobal(QPoint(0, more->height())));
        });
        layout->addWidget(moreButton);
        moreButton->show();
    }
    layout->addStretch(1);
    refreshIcons();
    refreshEnabled();
}

void NotificationCard::refreshIcons()
{
    const qreal dpr = devicePixelRatioF();
    const QColor color = palette().color(QPalette::WindowText);
    auto apply = [&](QToolButton *button) {
        if (button == nullptr)
            return;
        const auto kind = static_cast<popup_style::Glyph>(button->property("glyph").toInt());
        button->setIcon(QIcon(popup_style::glyph(kind, color, button->iconSize().width(), dpr)));
    };
    apply(closeButton);
    apply(sendButton);
    apply(moreButton);
    QPalette appPalette = palette();
    appPalette.setColor(QPalette::WindowText, popup_style::secondaryText(palette()));
    appLabel->setPalette(appPalette);
    body->setSecondary(false);
    messageLabel->setPalette(palette());
}

void NotificationCard::refreshEnabled()
{
    const bool enabled = online && !removed && !sending;
    for (QPushButton *b : qAsConst(actionButtons)) {
        b->setEnabled(enabled);
        b->setToolTip(online ? QString() : tr("The phone connection is down. Actions return when it reconnects.",
                                              "notif.offline.tooltip"));
    }
    if (moreButton) {
        moreButton->setEnabled(enabled);
        moreButton->setToolTip(online ? tr("More actions", "notif.more")
                                      : tr("The phone connection is down. Actions return when it reconnects.",
                                           "notif.offline.tooltip"));
    }
    replyEdit->setEnabled(enabled);
    refreshSendEnabled();
    closeButton->setToolTip(online ? tr("Dismiss", "notif.dismiss")
                                   : tr("Closes this popup only. The notification stays on the phone.",
                                        "notif.dismiss.offline"));
}

void NotificationCard::fitHeight()
{
    // Rows were just shown, hidden or rebuilt: drop the cached layout size first, otherwise the
    // height is one row short and the content overlaps the card border.
    layout()->invalidate();
    layout()->activate();
    setFixedHeight(qMax(popup_style::kCardMinHeight, layout()->sizeHint().height()));
    layout()->activate();
}

void NotificationCard::refreshSendEnabled()
{
    // An empty (or whitespace-only) reply is never sent.
    const bool enabled = online && !removed && !sending;
    sendButton->setEnabled(enabled && !replyEdit->text().trimmed().isEmpty());
}

void NotificationCard::setOnline(bool value)
{
    if (online == value)
        return;
    online = value;
    refreshEnabled();
}

void NotificationCard::updateEntry(const NotificationHelper::Entry &e, const QPixmap &icon)
{
    if (e.msg == entry.msg && sameActions(e.actions, entry.actions))
        return;
    const bool wasReplying = replyRow->isVisible();
    const int replyIndex = replyActionIndex;
    const QString typed = replyEdit->text();
    applyEntry(e, icon);
    bool stillThere = false;
    for (const NotificationHelper::Action &a : e.actions)
        stillThere = stillThere || (a.index == replyIndex && a.hasReply);
    if (wasReplying && stillThere) {
        buttonRow->hide();
        replyRow->show();
        replyEdit->setText(typed);
    } else if (wasReplying) {
        closeReply();
    }
    clearMessage();
    removed = false;
    refreshEnabled();
    remainingMs = baseDurationMs();
    fitHeight();
    emit sizeChanged();
    pulse();
}

void NotificationCard::openReply(int actionIndex)
{
    replyActionIndex = actionIndex;
    buttonRow->hide();
    replyRow->show();
    if (!keptReply.isEmpty() && keptReplyAge.isValid() && keptReplyAge.elapsed() < 30000)
        replyEdit->setText(keptReply);
    keptReply.clear();
    clearMessage();
    fitHeight();
    emit sizeChanged();
    // The user chose to type: this click may activate the window.
    activateWindow();
    replyEdit->setFocus(Qt::MouseFocusReason);
}

void NotificationCard::closeReply()
{
    if (!replyEdit->text().isEmpty()) {
        keptReply = replyEdit->text();
        keptReplyAge.start();
    }
    replyEdit->clear();
    replyRow->hide();
    buttonRow->setVisible(!entry.actions.isEmpty());
    replyActionIndex = -1;
    fitHeight();
    emit sizeChanged();
}

void NotificationCard::sendReply()
{
    const QString text = replyEdit->text().trimmed();
    if (text.isEmpty() || sending || replyActionIndex < 0)
        return;
    sending = true;
    keptReply = text;
    keptReplyAge.start();
    replyEdit->clear();
    replyEdit->setPlaceholderText(tr("Sending...", "notif.reply.sending"));
    refreshEnabled();
    clearMessage();
    emit actionRequested(currentIdentity, replyActionIndex, text);
}

QString NotificationCard::errorText(const QString &error) const
{
    if (error == QLatin1String("stale"))
        return tr("This notification changed. Try again.", "notif.err.stale");
    if (error == QLatin1String("not_found"))
        return tr("This notification is already gone from the phone.", "notif.err.not_found");
    if (error == QLatin1String("no_action"))
        return tr("This action is no longer available.", "notif.err.no_action");
    if (error == QLatin1String("no_reply_input"))
        return tr("This action cannot take a reply.", "notif.err.no_reply_input");
    if (error == QLatin1String("send_failed"))
        return tr("Android refused the action. Open it on the phone.", "notif.err.send_failed");
    if (error == QLatin1String("permission_denied"))
        return tr("FUP needs notification access on the phone.", "notif.err.permission_denied");
    if (error == QLatin1String("timeout"))
        return tr("The phone did not respond. Check the connection.", "notif.err.timeout");
    if (error == QLatin1String("not_connected") || error == QLatin1String("closed"))
        return tr("The phone connection is down. Actions return when it reconnects.",
                  "notif.offline.tooltip");
    // The code comes from the phone: plain text, short.
    return tr("Could not complete the action (%1).", "notif.err.generic")
        .arg(popup_style::sanitizePlain(error, 32).replace(QLatin1Char('\n'), QLatin1Char(' ')));
}

void NotificationCard::showActionResult(bool ok, const QString &error)
{
    const bool wasReply = sending;
    sending = false;
    replyEdit->setPlaceholderText(tr("Type a reply", "notif.reply.placeholder"));
    if (ok) {
        keptReply.clear();
        if (wasReply) {
            showMessage(tr("Sent", "notif.reply.sent"), false, 1200);
            replyRow->hide();
            QTimer::singleShot(1200, this, [this]() { dismissAnimated(); });
        } else {
            dismissAnimated();
        }
        return;
    }
    if (wasReply)
        replyEdit->setText(keptReply);
    refreshEnabled();
    showMessage(errorText(error), true, 6000);
}

void NotificationCard::showMessage(const QString &text, bool error, int ms)
{
    messageLabel->setText(popup_style::sanitizePlain(text, 300));
    messageIcon->setPixmap(error ? popup_style::glyph(popup_style::Glyph::Alert,
                                                      palette().color(QPalette::WindowText), 14,
                                                      devicePixelRatioF())
                                 : QPixmap());
    QPalette p = palette();
    if (!error)
        p.setColor(QPalette::WindowText, popup_style::secondaryText(palette()));
    messageLabel->setPalette(p);
    messageRow->show();
    messageTimer->stop();
    if (ms > 0)
        messageTimer->start(ms);
    fitHeight();
    emit sizeChanged();
}

void NotificationCard::clearMessage()
{
    messageTimer->stop();
    if (!messageRow->isVisible())
        return;
    messageRow->hide();
    fitHeight();
    emit sizeChanged();
}

void NotificationCard::markRemoved()
{
    if (replyRow->isVisible() && (sending || !replyEdit->text().isEmpty())) {
        removed = true;
        refreshEnabled();
        showMessage(tr("Cleared on the phone", "notif.removed"), false, 0);
        return;
    }
    dismissAnimated();
}

void NotificationCard::setQueuePressure(bool pressure)
{
    queuePressure = pressure;
    if (pressure)
        remainingMs = qMin(remainingMs, 4000);
}

bool NotificationCard::isBusy() const
{
    return sending;
}

int NotificationCard::baseDurationMs() const
{
    bool reply = false;
    for (const NotificationHelper::Action &a : entry.actions)
        reply = reply || a.hasReply;
    int ms = entry.actions.isEmpty() ? 6000 : (reply ? 15000 : 10000);
    if (queuePressure)
        ms = qMin(ms, 4000);
    return ms;
}

bool NotificationCard::paused() const
{
    if (hovered || sending)
        return true;
    if (replyRow->isVisible() && !replyEdit->text().isEmpty())
        return true;
    return isActiveWindow() && focusWidget() != nullptr;
}

void NotificationCard::tick()
{
    if (closing)
        return;
    if (paused()) {
        wasPausedFlag = true;
        return;
    }
    if (wasPausedFlag) {
        wasPausedFlag = false;
        remainingMs = qMax(remainingMs, 2000);
    }
    remainingMs -= kTickMs;
    if (remainingMs <= 0)
        dismissAnimated();
}

void NotificationCard::enterEvent(QEvent *event)
{
    hovered = true;
    QWidget::enterEvent(event);
}

void NotificationCard::leaveEvent(QEvent *event)
{
    hovered = false;
    QWidget::leaveEvent(event);
}

void NotificationCard::focusInEvent(QFocusEvent *event)
{
    QWidget::focusInEvent(event);
}

void NotificationCard::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        if (replyRow->isVisible()) {
            closeReply();
        } else {
            dismissAnimated();
        }
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace) {
        if (focusWidget() == nullptr || !qobject_cast<QLineEdit *>(focusWidget())) {
            emit dismissRequested(currentIdentity);
            dismissAnimated();
            event->accept();
            return;
        }
    }
    QWidget::keyPressEvent(event);
}

void NotificationCard::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::ActivationChange) {
        // Tab focus only while the card is the active window, so it never grabs keys.
        const Qt::FocusPolicy policy = isActiveWindow() ? Qt::TabFocus : Qt::NoFocus;
        for (QPushButton *b : qAsConst(actionButtons))
            b->setFocusPolicy(policy);
    } else if (event->type() == QEvent::PaletteChange
               || event->type() == QEvent::ApplicationPaletteChange) {
        refreshIcons();
        update();
    }
}

void NotificationCard::focusFirst()
{
    raise();
    activateWindow();
    for (QPushButton *b : qAsConst(actionButtons))
        b->setFocusPolicy(Qt::TabFocus);
    if (!actionButtons.isEmpty() && actionButtons.first()->isEnabled())
        actionButtons.first()->setFocus(Qt::TabFocusReason);
    else
        setFocus(Qt::OtherFocusReason);
}

void NotificationCard::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF bounds = QRectF(this->rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath path;
    path.addRoundedRect(bounds, popup_style::kCardRadius, popup_style::kCardRadius);
    QColor fill = popup_style::cardFill(palette());
    if (pulseAmount > 0) {
        QColor accent = palette().color(QPalette::Highlight);
        accent.setAlphaF(0.25 * pulseAmount);
        p.fillPath(path, fill);
        p.fillPath(path, accent);
    } else {
        p.fillPath(path, fill);
    }
    p.setPen(QPen(popup_style::cardBorder(palette()), 1));
    p.drawPath(path);
}

void NotificationCard::pulse()
{
    if (reduced)
        return;
    auto *animation = new QVariantAnimation(this);
    animation->setDuration(150);
    animation->setStartValue(1.0);
    animation->setEndValue(0.0);
    connect(animation, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        pulseAmount = v.toReal();
        update();
    });
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}

void NotificationCard::present(const QPoint &target, const QPoint &from)
{
    fitHeight();
    if (reduced) {
        move(target);
        setWindowOpacity(1.0);
        show();
    } else {
        move(from);
        setWindowOpacity(0.0);
        show();
        posAnimation = new QPropertyAnimation(this, "pos", this);
        posAnimation->setDuration(160);
        posAnimation->setEasingCurve(QEasingCurve::OutCubic);
        posAnimation->setStartValue(from);
        posAnimation->setEndValue(target);
        opacityAnimation = new QPropertyAnimation(this, "windowOpacity", this);
        opacityAnimation->setDuration(160);
        opacityAnimation->setEasingCurve(QEasingCurve::OutCubic);
        opacityAnimation->setStartValue(0.0);
        opacityAnimation->setEndValue(1.0);
        posAnimation->start(QAbstractAnimation::DeleteWhenStopped);
        opacityAnimation->start(QAbstractAnimation::DeleteWhenStopped);
    }
    QAccessibleEvent alert(this, QAccessible::Alert);
    QAccessible::updateAccessibility(&alert);
    timer->start();
}

void NotificationCard::moveTo(const QPoint &target)
{
    if (!isVisible() || reduced) {
        move(target);
        return;
    }
    // Also stops the enter slide: two animations on "pos" would fight over the final position.
    if (!posAnimation.isNull())
        posAnimation->stop();
    if (pos() == target)
        return;
    auto *animation = new QPropertyAnimation(this, "pos", this);
    animation->setDuration(120);
    animation->setEasingCurve(QEasingCurve::OutCubic);
    animation->setStartValue(pos());
    animation->setEndValue(target);
    posAnimation = animation;
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}

void NotificationCard::mousePressEvent(QMouseEvent *event)
{
    pressedOnCard = event->button() == Qt::LeftButton;
    QWidget::mousePressEvent(event);
}

void NotificationCard::mouseReleaseEvent(QMouseEvent *event)
{
    // Buttons, the reply field and the close button take their own clicks; only a click on the
    // card body gets here.
    if (pressedOnCard && event->button() == Qt::LeftButton && rect().contains(event->pos()) && !closing) {
        pressedOnCard = false;
        emit openRequested(currentIdentity);
        dismissAnimated();
        event->accept();
        return;
    }
    pressedOnCard = false;
    QWidget::mouseReleaseEvent(event);
}

void NotificationCard::dismissAnimated()
{
    if (closing)
        return;
    closing = true;
    timer->stop();
    if (reduced) {
        finishClose();
        return;
    }
    // The enter fade must not fight the exit fade over windowOpacity.
    if (!opacityAnimation.isNull())
        opacityAnimation->stop();
    auto *fade = new QPropertyAnimation(this, "windowOpacity", this);
    opacityAnimation = fade;
    fade->setDuration(120);
    fade->setStartValue(windowOpacity());
    fade->setEndValue(0.0);
    connect(fade, &QPropertyAnimation::finished, this, &NotificationCard::finishClose);
    fade->start(QAbstractAnimation::DeleteWhenStopped);
}

void NotificationCard::finishClose()
{
    hide();
    emit closed(currentIdentity);
}

// ---------------------------------------------------------------------------------------------
// QueueChip
// ---------------------------------------------------------------------------------------------

QueueChip::QueueChip(QWidget *parent) : QWidget(parent)
{
    prepareWindow(this);
    setFixedHeight(24);
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
}

void QueueChip::setCount(int count)
{
    text = tr("+%n more", "notif.queue.more", count);
    setFixedWidth(QFontMetrics(font()).horizontalAdvance(text) + 24);
    setAccessibleName(text);
    update();
}

void QueueChip::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF rect = QRectF(this->rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(QPen(popup_style::cardBorder(palette()), 1));
    p.setBrush(popup_style::cardFill(palette()));
    p.drawRoundedRect(rect, height() / 2.0, height() / 2.0);
    p.setPen(palette().color(QPalette::WindowText));
    p.drawText(this->rect(), Qt::AlignCenter, text);
}

// ---------------------------------------------------------------------------------------------
// NotificationStack
// ---------------------------------------------------------------------------------------------

NotificationStack::NotificationStack(Config *c, QObject *parent) : QObject(parent), config(c)
{
    connect(qApp, &QGuiApplication::screenAdded, this, [this]() { relayout(); });
    connect(qApp, &QGuiApplication::screenRemoved, this, [this]() {
        screen = nullptr;
        relayout();
    });
    connect(qApp, &QGuiApplication::primaryScreenChanged, this, [this]() { relayout(); });
}

NotificationStack::~NotificationStack()
{
    for (Visible &v : cards) {
        if (v.card != nullptr)
            delete v.card;
    }
    cards.clear();
    delete chip;
}

bool NotificationStack::reduced() const
{
    return popup_style::reducedMotion(config->uiSetting("ui/reducedMotion", "auto").toString());
}

QPixmap NotificationStack::iconFor(Device *device, const NotificationHelper::Entry &entry) const
{
    QString path = Defs::safeIconFile(device->id(), entry.icon);
    if (path.isEmpty())
        path = Defs::safeIconFile(device->id(), entry.pkgId);
    if (path.isEmpty())
        path = QStringLiteral(":/phone");
    QPixmap pixmap(path);
    if (pixmap.isNull())
        pixmap = QPixmap(QStringLiteral(":/phone"));
    return pixmap;
}

void NotificationStack::trackDeviceSignals(Device *device)
{
    if (tracked.contains(device))
        return;
    tracked.insert(device);
    connect(device, &Device::commandChannelChanged, this, [this, device](bool up) {
        for (Visible &v : cards) {
            if (v.device == device && v.card != nullptr)
                v.card->setOnline(up);
        }
    });
    connect(device, &QObject::destroyed, this, [this, device]() {
        tracked.remove(device);
        for (int i = queue.size() - 1; i >= 0; --i) {
            if (queue.at(i).device.isNull())
                queue.removeAt(i);
        }
    });
}

void NotificationStack::post(Device *device, const NotificationHelper::Entry &entry)
{
    if (device == nullptr)
        return;
    trackDeviceSignals(device);

    for (Visible &v : cards) {
        if (v.entry.identity == entry.identity) {
            v.entry = entry;
            v.card->updateEntry(entry, iconFor(device, entry));
            return;
        }
    }
    for (Queued &q : queue) {
        if (q.entry.identity == entry.identity) {
            q.entry = entry;
            return;
        }
    }
    // Known cards were refreshed above (postTime, actions, text); only a NEW card needs popup.
    if (!entry.popup)
        return;
    if (cards.size() < popup_style::kMaxVisibleCards) {
        createCard(device, entry);
        return;
    }
    if (queue.size() >= popup_style::kMaxQueuedCards)
        queue.removeFirst();
    queue.append({QPointer<Device>(device), entry});
    updatePressure();
    relayout();
}

void NotificationStack::createCard(Device *device, const NotificationHelper::Entry &entry)
{
    auto *card = new NotificationCard(entry, iconFor(device, entry), reduced());
    card->setOnline(device->commandChannelUp());
    connect(card, &NotificationCard::actionRequested, this, &NotificationStack::sendAction);
    connect(card, &NotificationCard::dismissRequested, this, &NotificationStack::sendDismiss);
    connect(card, &NotificationCard::openRequested, this, &NotificationStack::sendOpen);
    connect(card, &NotificationCard::closed, this, &NotificationStack::onCardClosed);
    connect(card, &NotificationCard::sizeChanged, this, [this]() { relayout(); });
    cards.append({QPointer<Device>(device), card, entry});
    updatePressure();
    // Positions are computed first so the card slides in from the right place.
    relayout();
    const QPoint target = card->pos();
    const popup_style::Corner corner =
        popup_style::corner(config->uiSetting("ui/popupCorner", "auto").toString());
    const bool right = corner == popup_style::Corner::TopRight
                       || corner == popup_style::Corner::BottomRight;
    card->present(target, target + QPoint(right ? 16 : -16, 0));
}

void NotificationStack::updatePressure()
{
    const bool pressure = !queue.isEmpty();
    for (Visible &v : cards)
        v.card->setQueuePressure(pressure);
}

void NotificationStack::remove(const QString &identity)
{
    for (int i = 0; i < queue.size(); ++i) {
        if (queue.at(i).entry.identity == identity) {
            queue.removeAt(i);
            updatePressure();
            relayout();
            return;
        }
    }
    for (Visible &v : cards) {
        if (v.entry.identity == identity) {
            v.card->markRemoved();
            return;
        }
    }
}

void NotificationStack::clearDevice(Device *device)
{
    for (int i = queue.size() - 1; i >= 0; --i) {
        if (queue.at(i).device == device)
            queue.removeAt(i);
    }
    // With reduced motion dismissAnimated() closes synchronously and edits `cards`: iterate a copy.
    QList<QPointer<NotificationCard>> doomed;
    for (const Visible &v : qAsConst(cards)) {
        if (v.device == device)
            doomed.append(v.card);
    }
    for (const QPointer<NotificationCard> &card : qAsConst(doomed)) {
        if (!card.isNull())
            card->dismissAnimated();
    }
}

void NotificationStack::onCardClosed(const QString &identity)
{
    for (int i = 0; i < cards.size(); ++i) {
        if (cards.at(i).entry.identity == identity && cards.at(i).card == sender()) {
            NotificationCard *card = cards.at(i).card;
            cards.removeAt(i);
            card->deleteLater();
            break;
        }
    }
    promoteQueued();
    updatePressure();
    relayout();
}

void NotificationStack::promoteQueued()
{
    while (cards.size() < popup_style::kMaxVisibleCards && !queue.isEmpty()) {
        const Queued next = queue.takeFirst();
        if (next.device.isNull())
            continue;
        createCard(next.device, next.entry);
    }
}

void NotificationStack::sendAction(const QString &identity, int index, const QString &reply)
{
    for (Visible &v : cards) {
        if (v.entry.identity != identity)
            continue;
        QPointer<NotificationCard> card = v.card;
        if (v.device.isNull()) {
            card->showActionResult(false, QStringLiteral("not_connected"));
            return;
        }
        v.device->notificationAction(v.entry.key, index, reply, v.entry.postTime,
                                     [card](const Device::CommandResult &result) {
                                         if (!card.isNull())
                                             card->showActionResult(result.ok, result.error);
                                     });
        return;
    }
}

void NotificationStack::sendOpen(const QString &identity)
{
    for (Visible &v : cards) {
        if (v.entry.identity != identity)
            continue;
        if (!v.device.isNull())
            emit openRequested(v.device->id(), v.entry.pkgId, v.entry.key);
        return;
    }
}

void NotificationStack::sendDismiss(const QString &identity)
{
    for (Visible &v : cards) {
        if (v.entry.identity != identity)
            continue;
        // Offline: the (x) only closes the popup. Errors are only logged: the user already
        // got rid of the card.
        if (v.device.isNull() || !v.device->commandChannelUp() || v.entry.key.isEmpty())
            return;
        v.device->dismissNotification(v.entry.key, [](const Device::CommandResult &result) {
            if (!result.ok && result.error != QLatin1String("not_dismissable")
                && result.error != QLatin1String("not_found"))
                qWarning() << "dismiss failed:" << result.error;
        });
        return;
    }
}

void NotificationStack::showAll()
{
    for (Visible &v : cards)
        v.card->raise();
    if (!cards.isEmpty())
        cards.first().card->focusFirst();
}

void NotificationStack::addPinned(QWidget *panel)
{
    if (panel == nullptr)
        return;
    for (const QPointer<QWidget> &w : qAsConst(pinned)) {
        if (w == panel)
            return;
    }
    pinned.append(QPointer<QWidget>(panel));
    relayout();
}

void NotificationStack::removePinned(QWidget *panel)
{
    for (int i = pinned.size() - 1; i >= 0; --i) {
        if (pinned.at(i).isNull() || pinned.at(i) == panel)
            pinned.removeAt(i);
    }
    relayout();
}

QScreen *NotificationStack::targetScreen()
{
    if (!screen.isNull())
        return screen;
    QScreen *chosen = nullptr;
    if (!anchorWindow.isNull() && anchorWindow->isVisible() && anchorWindow->windowHandle())
        chosen = anchorWindow->windowHandle()->screen();
    if (chosen == nullptr)
        chosen = QGuiApplication::primaryScreen();
    screen = chosen;
    if (chosen != nullptr) {
        // The stack follows the work area (Dock, menu bar, taskbar).
        connect(chosen, &QScreen::availableGeometryChanged, this, [this]() { relayout(); },
                Qt::UniqueConnection);
    }
    return chosen;
}

void NotificationStack::relayout()
{
    QList<QWidget *> items;
    for (int i = pinned.size() - 1; i >= 0; --i) {
        if (pinned.at(i).isNull())
            pinned.removeAt(i);
    }
    for (const QPointer<QWidget> &w : qAsConst(pinned)) {
        if (w->isVisible() || w->property("popupPending").toBool())
            items.append(w);
    }
    for (Visible &v : cards)
        items.append(v.card);

    if (items.isEmpty() && queue.isEmpty()) {
        screen = nullptr;
        delete chip;
        chip = nullptr;
        return;
    }
    QScreen *s = targetScreen();
    if (s == nullptr)
        return;
    const QRect area = s->availableGeometry();
    const popup_style::Corner corner =
        popup_style::corner(config->uiSetting("ui/popupCorner", "auto").toString());
    const bool right = corner == popup_style::Corner::TopRight
                       || corner == popup_style::Corner::BottomRight;
    const bool top = corner == popup_style::Corner::TopRight
                     || corner == popup_style::Corner::TopLeft;
    int topMargin = popup_style::kMargin;
#ifdef Q_OS_MAC
    topMargin = 8;
#endif
    const int x = right ? area.right() + 1 - popup_style::kMargin - popup_style::kCardWidth
                        : area.left() + popup_style::kMargin;
    int cursor = top ? area.top() + topMargin : area.bottom() + 1 - popup_style::kMargin;

    auto place = [&](QWidget *w, bool animated) {
        const int h = w->height();
        const int y = top ? cursor : cursor - h;
        const QPoint target(right ? area.right() + 1 - popup_style::kMargin - w->width() : x, y);
        if (auto *card = qobject_cast<NotificationCard *>(w)) {
            if (animated)
                card->moveTo(target);
            else
                card->move(target);
        } else {
            w->move(target);
        }
        cursor += top ? h + popup_style::kGap : -(h + popup_style::kGap);
    };
    for (QWidget *w : items)
        place(w, w->isVisible());

    if (!queue.isEmpty()) {
        if (chip == nullptr)
            chip = new QueueChip();
        chip->setCount(queue.size());
        const int y = top ? cursor : cursor - chip->height();
        chip->move(right ? area.right() + 1 - popup_style::kMargin - chip->width() : x, y);
        chip->show();
    } else {
        delete chip;
        chip = nullptr;
    }
}
