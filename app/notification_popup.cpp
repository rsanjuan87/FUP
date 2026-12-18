#include "notification_popup.h"

#include "Defs.h"
#include "Device.h"
#include "config.h"
#include "elided_text_label.h"
#include "mac_material.h"
#include "popup_style.h"

#include <algorithm>
#include <QAccessible>
#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QDateTime>
#include <QImage>
#include <QLocale>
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
                                   const Info &cardInfo, bool reducedMotion, QWidget *parent)
    : QWidget(parent), skin(&notification_skin::forSetting(cardInfo.skin)), info(cardInfo),
      reduced(reducedMotion)
{
    prepareWindow(this);
    setFocusPolicy(Qt::NoFocus);
    setLayoutDirection(Qt::LayoutDirectionAuto);
    margin = skin->shadow;
    setFixedWidth(skin->width + 2 * margin);
    colors = skin->resolve(palette());

    buildLayout();

    timer = new QTimer(this);
    timer->setInterval(kTickMs);
    connect(timer, &QTimer::timeout, this, &NotificationCard::tick);
    messageTimer = new QTimer(this);
    messageTimer->setSingleShot(true);
    connect(messageTimer, &QTimer::timeout, this, &NotificationCard::clearMessage);
    clockTimer = new QTimer(this);
    clockTimer->setInterval(30000);
    connect(clockTimer, &QTimer::timeout, this, &NotificationCard::refreshTime);

    connect(closeButton, &QToolButton::clicked, this, [this]() {
        emit dismissRequested(currentIdentity);
        dismissAnimated();
    });
    // returnPressed (not key events) so an IME composition Enter is not taken.
    connect(replyEdit, &QLineEdit::returnPressed, this, &NotificationCard::sendReply);
    connect(sendButton, &QToolButton::clicked, this, &NotificationCard::sendReply);
    connect(replyEdit, &QLineEdit::textChanged, this, [this]() { refreshSendEnabled(); });

#ifdef Q_OS_MAC
    if (skin->material) {
        // Vibrancy behind the card; the card paints a plain translucent fill while it is not there.
        material = new MacMaterial(this, mac_effects::Material::Popover, mac_effects::Blending::BehindWindow,
                                   skin->radius, QMargins(margin, margin, margin, margin));
    }
#endif

    applyStyle();
    applyEntry(e, icon);
    remainingMs = baseDurationMs();
    refreshIcons();
    refreshTime();
    // The stack reads height() before present(): size the card now so it is placed correctly.
    fitHeight();
}

NotificationCard::~NotificationCard() = default;

int NotificationCard::columnWidth() const
{
    const int inner = skin->width - 2 * skin->padding;
    return skin->layout == notification_skin::Layout::IconLeft ? inner - skin->iconSize - 12 : inner;
}

int NotificationCard::trailingWidth() const
{
    if (!skin->showTime && skin->closeOnHover)
        return 24;
    QFont f;
    f.setPixelSize(skin->smallPx);
    const int timeW = skin->showTime ? QFontMetrics(f).horizontalAdvance(QStringLiteral("99 min")) + 4 : 0;
    if (skin->closeOnHover)
        return qMax(timeW, 24);
    return timeW + (timeW > 0 ? 6 : 0) + 24;
}

void NotificationCard::buildLayout()
{
    using notification_skin::Layout;
    const int pad = skin->padding;
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(margin + pad, margin + pad, margin + pad, margin + pad);
    root->setSpacing(skin->spacing);

    QFont smallFont;
    smallFont.setPixelSize(skin->smallPx);
    QFont titleFont;
    titleFont.setPixelSize(skin->titlePx);
    titleFont.setWeight(skin->titleBold ? QFont::DemiBold : QFont::Normal);

    iconLabel = new QLabel(this);
    iconLabel->setFixedSize(skin->iconSize, skin->iconSize);
    iconLabel->setAttribute(Qt::WA_TransparentForMouseEvents);

    appLabel = new QLabel(this);
    appLabel->setTextFormat(Qt::PlainText);
    appLabel->setFont(smallFont);
    subtitleLabel = new QLabel(this);
    subtitleLabel->setTextFormat(Qt::PlainText);
    subtitleLabel->setFont(smallFont);
    titleLabel = new QLabel(this);
    titleLabel->setTextFormat(Qt::PlainText);
    titleLabel->setFont(titleFont);
    for (QLabel *l : {appLabel, subtitleLabel, titleLabel})
        l->setAttribute(Qt::WA_TransparentForMouseEvents);

    // Time and close button share one slot at the right of the first row.
    trailing = new QWidget(this);
    trailing->setFixedSize(trailingWidth(), 24);
    auto *trailingLayout = new QHBoxLayout(trailing);
    trailingLayout->setContentsMargins(0, 0, 0, 0);
    trailingLayout->setSpacing(6);
    trailingLayout->addStretch(1);
    timeLabel = new QLabel(trailing);
    timeLabel->setFont(smallFont);
    timeLabel->setTextFormat(Qt::PlainText);
    timeLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    timeLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    timeLabel->setVisible(skin->showTime);
    closeButton = makeGlyphButton(trailing, popup_style::Glyph::Close, tr("Dismiss", "notif.dismiss"), 24, 11);
    closeButton->setObjectName(QStringLiteral("close"));
    trailingLayout->addWidget(timeLabel);
    trailingLayout->addWidget(closeButton);
    closeButton->setVisible(!skin->closeOnHover);

    body = new ElidedTextLabel(this);
    body->setMaxLines(4);
    body->setMaxChars(1000);
    body->setTextWidth(columnWidth());
    QFont bodyFont;
    bodyFont.setPixelSize(skin->textPx);
    body->setFont(bodyFont);

    messageRow = new QWidget(this);
    auto *messageLayout = new QHBoxLayout(messageRow);
    messageLayout->setContentsMargins(0, 0, 0, 0);
    messageLayout->setSpacing(6);
    messageIcon = new QLabel(messageRow);
    messageIcon->setFixedSize(14, 14);
    messageLabel = new QLabel(messageRow);
    messageLabel->setTextFormat(Qt::PlainText);
    messageLabel->setWordWrap(true);
    messageLabel->setFixedWidth(columnWidth() - 20);
    QFont messageFont;
    messageFont.setPixelSize(skin->smallPx + 1);
    messageLabel->setFont(messageFont);
    messageLayout->addWidget(messageIcon, 0, Qt::AlignTop);
    messageLayout->addWidget(messageLabel, 1);
    messageRow->hide();

    buttonRow = new QWidget(this);
    auto *buttons = new QHBoxLayout(buttonRow);
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->setSpacing(kButtonSpacing);

    replyRow = new QWidget(this);
    auto *replyLayout = new QHBoxLayout(replyRow);
    replyLayout->setContentsMargins(0, 0, 0, 0);
    replyLayout->setSpacing(kButtonSpacing);
    replyEdit = new QLineEdit(replyRow);
    replyEdit->setFixedHeight(skin->buttonHeight);
    replyEdit->setMaxLength(kMaxReplyLength);
    replyEdit->setPlaceholderText(tr("Type a reply", "notif.reply.placeholder"));
    replyEdit->setFocusPolicy(Qt::ClickFocus);
    replyEdit->setAccessibleName(tr("Type a reply", "notif.reply.placeholder"));
    sendButton = makeGlyphButton(replyRow, popup_style::Glyph::Send, tr("Send", "notif.reply.send"),
                                 skin->buttonHeight, 14);
    sendButton->setAutoRaise(false);
    sendButton->setObjectName(QStringLiteral("send"));
    replyLayout->addWidget(replyEdit, 1);
    replyLayout->addWidget(sendButton);
    replyRow->hide();

    if (skin->layout == Layout::IconLeft) {
        auto *main = new QHBoxLayout();
        main->setSpacing(12);
        main->setContentsMargins(0, 0, 0, 0);
        main->addWidget(iconLabel, 0, Qt::AlignTop);
        auto *column = new QVBoxLayout();
        column->setSpacing(2);
        column->setContentsMargins(0, 0, 0, 0);
        main->addLayout(column, 1);
        if (skin->showAppHeader)
            column->addWidget(appLabel);
        else
            appLabel->hide();
        auto *titleRow = new QHBoxLayout();
        titleRow->setSpacing(6);
        titleRow->setContentsMargins(0, 0, 0, 0);
        titleRow->addWidget(titleLabel, 1);
        titleRow->addWidget(trailing, 0, Qt::AlignTop);
        column->addLayout(titleRow);
        if (skin->showSubtitle)
            column->addWidget(subtitleLabel);
        else
            subtitleLabel->hide();
        column->addSpacing(2);
        column->addWidget(body);
        column->addWidget(messageRow);
        column->addSpacing(skin->spacing - 2);
        column->addWidget(buttonRow);
        column->addWidget(replyRow);
        root->addLayout(main);
        titleLabel->setFixedWidth(columnWidth() - trailingWidth() - 6);
        appLabel->setFixedWidth(columnWidth());
        subtitleLabel->setFixedWidth(columnWidth());
    } else {
        auto *header = new QHBoxLayout();
        header->setSpacing(8);
        header->setContentsMargins(0, 0, 0, 0);
        header->addWidget(iconLabel, 0, Qt::AlignVCenter);
        header->addWidget(appLabel, 1, Qt::AlignVCenter);
        header->addWidget(trailing, 0, Qt::AlignVCenter);
        root->addLayout(header);
        subtitleLabel->hide();
        root->addWidget(titleLabel);
        root->addWidget(body);
        root->addWidget(messageRow);
        root->addWidget(buttonRow);
        root->addWidget(replyRow);
        appLabel->setFixedWidth(columnWidth() - skin->iconSize - trailingWidth() - 16);
        titleLabel->setFixedWidth(columnWidth());
    }
    // The small icon of the header shares the label; everything else sits in the text column.
    refreshHover();
}

void NotificationCard::refreshHover()
{
    if (!skin->closeOnHover)
        return;
    // The close button takes the place of the time while the pointer is over the card.
    closeButton->setVisible(hovered);
    timeLabel->setVisible(skin->showTime && !hovered);
}

void NotificationCard::applyStyle()
{
    const auto &c = colors;
    auto css = [](const QColor &col) {
        return QStringLiteral("rgba(%1,%2,%3,%4)").arg(col.red()).arg(col.green()).arg(col.blue())
            .arg(QString::number(col.alphaF(), 'f', 3));
    };
    const int buttonPad = skin->buttonsFlat ? 12 : 12;
    QString sheet;
    sheet += QStringLiteral(
        "QPushButton { background: %1; color: %2; border: %3; border-radius: %4px; padding: 0 %5px;"
        " font-size: %6px; }"
        "QPushButton:hover { background: %7; }"
        "QPushButton:pressed { background: %8; }"
        "QPushButton:disabled { color: %9; }"
        "QPushButton[primary=\"true\"] { background: %10; color: %11; border: none; }"
        "QPushButton[primary=\"true\"]:hover { background: %12; }"
        "QToolButton#close { border: none; border-radius: 12px; background: transparent; }"
        "QToolButton#close:hover { background: %13; }"
        "QToolButton#send { border: %3; border-radius: %4px; background: %1; }"
        "QToolButton#send:hover { background: %7; }"
        "QToolButton#send:disabled { background: transparent; }"
        "QToolButton#more { border: none; border-radius: %4px; background: %1; }"
        "QToolButton#more:hover { background: %7; }"
        "QLineEdit { background: %14; color: %2; border: 1px solid %15; border-radius: %4px;"
        " padding: 0 8px; font-size: %6px; selection-background-color: %10; selection-color: %11; }")
        .arg(css(c.buttonFill), css(c.buttonText),
             c.buttonBorder.alpha() > 0 ? QStringLiteral("1px solid ") + css(c.buttonBorder) : QStringLiteral("none"))
        .arg(skin->buttonRadius).arg(buttonPad).arg(skin->buttonPx)
        .arg(css(c.buttonHover), css(c.buttonPressed), css(c.secondary))
        .arg(css(c.primaryFill), css(c.primaryText), css(c.primaryHover), css(c.closeHover),
             css(c.inputFill), css(c.inputBorder));
    setStyleSheet(sheet);

    auto tint = [](QWidget *w, const QColor &color) {
        QPalette p = w->palette();
        p.setColor(QPalette::WindowText, color);
        p.setColor(QPalette::Text, color);
        w->setPalette(p);
    };
    tint(titleLabel, c.title);
    tint(appLabel, c.secondary);
    tint(subtitleLabel, c.secondary);
    tint(timeLabel, c.secondary);
    tint(body, c.text);
    tint(messageLabel, c.text);
}

QString NotificationCard::relativeTime() const
{
    if (entry.postTime <= 0)
        return QString();
    const qint64 seconds = (QDateTime::currentMSecsSinceEpoch() - entry.postTime) / 1000;
    if (seconds < 45)
        return tr("now", "notif.time.now");
    const qint64 minutes = seconds / 60;
    if (minutes < 60)
        return tr("%1 min", "notif.time.minutes").arg(qMax<qint64>(1, minutes));
    return QLocale().toString(QDateTime::fromMSecsSinceEpoch(entry.postTime).time(), QLocale::ShortFormat);
}

void NotificationCard::refreshTime()
{
    if (timeLabel == nullptr || !skin->showTime)
        return;
    timeLabel->setText(relativeTime());
}

void NotificationCard::applyEntry(const NotificationHelper::Entry &e, const QPixmap &icon)
{
    entry = e;
    currentIdentity = e.identity;
    appIcon = icon;
    const QString sender = popup_style::sanitizePlain(e.pkgName, 128).replace(QLatin1Char('\n'), QLatin1Char(' '));
    const QString app = popup_style::sanitizePlain(info.appName.isEmpty() ? e.pkgId : info.appName, 96)
                            .replace(QLatin1Char('\n'), QLatin1Char(' '));
    QString appLine = app;
    if (!info.deviceName.isEmpty())
        appLine += QStringLiteral(" · ") + popup_style::sanitizePlain(info.deviceName, 64)
                                                     .replace(QLatin1Char('\n'), QLatin1Char(' '));
    // The phone puts the sender / conversation in the title. Without one the app name is the title.
    const QString title = sender.isEmpty() ? app : sender;
    auto elided = [](QLabel *label, const QString &text) {
        label->setText(QFontMetrics(label->font()).elidedText(text, Qt::ElideRight, label->width()));
    };
    elided(titleLabel, title);
    elided(appLabel, appLine);
    elided(subtitleLabel, appLine);
    body->setText(e.msg);
    setAccessibleName(title + QStringLiteral(": ") + body->text());
    iconLabel->setPixmap(popup_style::roundedPixmap(icon, skin->iconSize,
                                                    skin->iconRadius < 0 ? skin->iconSize / 2 : skin->iconRadius,
                                                    devicePixelRatioF()));
    rebuildActions();
    refreshTime();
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

    // Row plan: the local Copy button (detected one-time code) first, then the phone actions that
    // fit, then "..." for the rest.
    struct Slot { QString title; int index; bool hasReply; bool local; };
    QList<Slot> plan;
    if (hasOtp)
        plan.append({tr("Copy", "otp.copy"), NotificationHelper::kOtpCopyActionIndex, false, true});
    const int maxInline = hasOtp ? 2 : 3;
    const int inlineActions = qMin(count, maxInline);
    const bool overflow = count > maxInline;
    for (int i = 0; i < inlineActions; ++i) {
        const auto &a = entry.actions.at(i);
        plan.append({popup_style::sanitizePlain(a.title, 64).replace(QLatin1Char('\n'), QLatin1Char(' ')),
                      a.index, a.hasReply, false});
    }

    const int rowWidth = columnWidth();
    const int moreWidth = overflow ? skin->buttonHeight + kButtonSpacing : 0;
    const int available = rowWidth - moreWidth - kButtonSpacing * qMax(0, plan.size() - 1);
    QFont buttonFont;
    buttonFont.setPixelSize(skin->buttonPx);
    const QFontMetrics fm(buttonFont);
    const int minWidth = skin->buttonsFlat ? 48 : 64;
    QList<int> widths;
    for (const Slot &slot : plan)
        widths.append(qMax(minWidth, fm.horizontalAdvance(slot.title) + 28));
    if (skin->buttonsStretch) {
        // Equal parts of the row, like the system banners.
        const int each = qMax(minWidth, available / qMax(1, plan.size()));
        for (int &w : widths)
            w = each;
    } else {
        int total = 0;
        for (int w : qAsConst(widths))
            total += w;
        if (total > available) {
            // The longest buttons give up space first (water filling); text is elided.
            int remaining = available;
            QList<int> order;
            for (int i = 0; i < widths.size(); ++i)
                order.append(i);
            std::sort(order.begin(), order.end(), [&](int a, int b) { return widths[a] < widths[b]; });
            for (int k = 0; k < order.size(); ++k) {
                const int share = remaining / (order.size() - k);
                const int i = order.at(k);
                widths[i] = qMin(widths[i], share);
                remaining -= widths[i];
            }
        }
    }

    // The accent button: the reply action, or the only action.
    int primary = -1;
    if (skin->primaryAccent) {
        for (int i = 0; i < plan.size(); ++i) {
            if (plan[i].local || plan[i].hasReply) {
                primary = i;
                break;
            }
        }
        if (primary < 0 && plan.size() == 1)
            primary = 0;
    }

    for (int i = 0; i < plan.size(); ++i) {
        const Slot slot = plan.at(i);
        auto *button = new QPushButton(buttonRow);
        button->setFocusPolicy(Qt::NoFocus);
        button->setFixedHeight(skin->buttonHeight);
        button->setFixedWidth(widths.at(i));
        button->setText(mnemonicSafe(fm.elidedText(slot.title, Qt::ElideMiddle, widths.at(i) - 24)));
        button->setAccessibleName(slot.local ? tr("Copy code", "otp.copy.accessible") : slot.title);
        if (i == primary)
            button->setProperty("primary", true);
        if (slot.local) {
            connect(button, &QPushButton::clicked, this, [this]() {
                QGuiApplication::clipboard()->setText(entry.otp.code);
                const bool ok = QGuiApplication::clipboard()->text() == entry.otp.code;
                showMessage(ok ? tr("Copied", "otp.copied") : tr("Could not copy", "otp.copy_failed"),
                            !ok, 1500);
            });
        } else {
            const int index = slot.index;
            const bool hasReply = slot.hasReply;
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
            actionButtons.append(button);
        }
        layout->addWidget(button);
        button->show();  // children added to a shown parent stay hidden until shown; sizes need them
    }
    if (overflow) {
        moreButton = makeGlyphButton(buttonRow, popup_style::Glyph::More,
                                     tr("More actions", "notif.more"), skin->buttonHeight, 16);
        moreButton->setAutoRaise(false);
        moreButton->setObjectName(QStringLiteral("more"));
        auto *menu = new QMenu(moreButton);
        for (int i = inlineActions; i < count; ++i) {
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
    layout->addStretch(skin->buttonsStretch ? 0 : 1);
    refreshIcons();
    refreshEnabled();
}

void NotificationCard::refreshIcons()
{
    const qreal dpr = devicePixelRatioF();
    const QColor color = colors.title;
    auto apply = [&](QToolButton *button) {
        if (button == nullptr)
            return;
        const auto kind = static_cast<popup_style::Glyph>(button->property("glyph").toInt());
        button->setIcon(QIcon(popup_style::glyph(kind, color, button->iconSize().width(), dpr)));
    };
    apply(closeButton);
    apply(sendButton);
    apply(moreButton);
    body->setSecondary(false);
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

bool NotificationCard::updateEntry(const NotificationHelper::Entry &e, const QPixmap &icon)
{
    if (e.msg == entry.msg && sameActions(e.actions, entry.actions))
        return false;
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
    return true;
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
    messageIcon->setPixmap(error ? popup_style::glyph(popup_style::Glyph::Alert, colors.title, 14,
                                                      devicePixelRatioF())
                                 : QPixmap());
    QPalette p = messageLabel->palette();
    p.setColor(QPalette::WindowText, error ? colors.title : colors.secondary);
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
    refreshHover();
    QWidget::enterEvent(event);
}

void NotificationCard::leaveEvent(QEvent *event)
{
    hovered = false;
    refreshHover();
    QWidget::leaveEvent(event);
}

void NotificationCard::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
#ifdef Q_OS_MAC
    // With the material the system shadow follows the rounded shape; every other skin paints its
    // own shadow, and the system one would draw a hard ring around it.
    mac_effects::setSystemShadow(this, skin->material);
#endif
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
        const notification_skin::Colors next = skin->resolve(palette());
        // Setting the style sheet and the label palettes raises more palette events: only react
        // to a real change of the light / dark colors.
        if (next.fill != colors.fill || next.title != colors.title) {
            colors = next;
            shadowCache = QImage();
            applyStyle();
            refreshIcons();
            update();
        }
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

QImage NotificationCard::shadowImage() const
{
    // A soft drop shadow, drawn once per size: the rounded shape blurred with three box passes.
    const QString key = QStringLiteral("%1x%2/%3/%4").arg(width()).arg(height()).arg(margin)
                            .arg(popup_style::isDark(palette()) ? 1 : 0);
    if (!shadowCache.isNull() && shadowKey == key)
        return shadowCache;
    QImage image(size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    {
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 255));
        p.drawRoundedRect(QRectF(margin, margin + margin / 4.0, width() - 2.0 * margin, height() - 2.0 * margin),
                          skin->radius, skin->radius);
    }
    const int radius = qMax(2, margin / 2);
    const int w = image.width(), h = image.height();
    QVector<quint8> a(w * h), t(w * h);
    for (int y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 0; x < w; ++x)
            a[y * w + x] = qAlpha(line[x]);
    }
    auto pass = [&](const QVector<quint8> &src, QVector<quint8> &dst, bool horizontal) {
        const int n = horizontal ? w : h, lines = horizontal ? h : w;
        const int window = radius * 2 + 1;
        for (int l = 0; l < lines; ++l) {
            int sum = 0;
            auto at = [&](int i) -> int {
                if (i < 0 || i >= n)
                    return 0;
                return horizontal ? src[l * w + i] : src[i * w + l];
            };
            for (int i = -radius; i <= radius; ++i)
                sum += at(i);
            for (int i = 0; i < n; ++i) {
                const quint8 v = quint8(sum / window);
                if (horizontal)
                    dst[l * w + i] = v;
                else
                    dst[i * w + l] = v;
                sum += at(i + radius + 1) - at(i - radius);
            }
        }
    };
    for (int k = 0; k < 2; ++k) {
        pass(a, t, true);
        pass(t, a, false);
    }
    const qreal opacity = popup_style::isDark(palette()) ? 0.55 : 0.30;
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const int alpha = qBound(0, int(a[y * w + x] * opacity), 255);
            line[x] = qPremultiply(qRgba(0, 0, 0, alpha));
        }
    }
    shadowCache = image;
    shadowKey = key;
    return image;
}

void NotificationCard::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (margin > 0)
        p.drawImage(0, 0, shadowImage());
    const QRectF bounds = QRectF(margin, margin, width() - 2.0 * margin, height() - 2.0 * margin);
    QPainterPath path;
    path.addRoundedRect(bounds.adjusted(0.5, 0.5, -0.5, -0.5), skin->radius, skin->radius);
    const bool onMaterial = material != nullptr && material->isActive();
    if (onMaterial) {
        // The vibrancy is the surface; a faint tint keeps the text readable on any wallpaper.
        QColor tint = colors.fill;
        tint.setAlpha(popup_style::isDark(palette()) ? 70 : 90);
        p.fillPath(path, tint);
    } else {
        p.fillPath(path, colors.fill);
    }
    if (pulseAmount > 0) {
        QColor accent = colors.primaryFill;
        accent.setAlphaF(0.25 * pulseAmount);
        p.fillPath(path, accent);
    }
    if (colors.border.alpha() > 0) {
        p.setPen(QPen(colors.border, 1));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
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
    // The icon of the app itself first. The icon the phone sends with the notification is the small
    // status-bar icon: a white silhouette that is unreadable on a card.
    QString path = Defs::safeIconFile(device->id(), entry.pkgId);
    if (path.isEmpty())
        path = Defs::safeIconFile(device->id(), entry.icon);
    if (path.isEmpty())
        path = QStringLiteral(":/phone");
    QPixmap pixmap(path);
    if (pixmap.isNull())
        pixmap = QPixmap(QStringLiteral(":/phone"));
    return pixmap;
}

NotificationCard::Info NotificationStack::infoFor(Device *device, const NotificationHelper::Entry &entry) const
{
    NotificationCard::Info info;
    if (infoProvider)
        info = infoProvider(device, entry);
    info.skin = config->uiSetting("ui/notificationSkin", "auto").toString();
    return info;
}

popup_style::Corner NotificationStack::cornerFor() const
{
    // While a preview is up the stack goes where that skin would put it.
    const QString skinSetting = !preview.isNull() ? previewSkin
                                                  : config->uiSetting("ui/notificationSkin", "auto").toString();
    return popup_style::corner(config->uiSetting("ui/popupCorner", "auto").toString(),
                               notification_skin::forSetting(skinSetting).corner);
}

bool NotificationStack::soundEnabled() const
{
    return config->uiSetting("ui/notificationSound", true).toBool();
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
            if (v.card->updateEntry(entry, iconFor(device, entry)) && soundEnabled() && !entry.silent)
                popup_style::playNotificationSound();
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
    auto *card = new NotificationCard(entry, iconFor(device, entry), infoFor(device, entry), reduced());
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
    const popup_style::Corner corner = cornerFor();
    const bool right = corner == popup_style::Corner::TopRight
                       || corner == popup_style::Corner::BottomRight;
    const bool center = corner == popup_style::Corner::TopCenter;
    // Slides in from the side of its corner; the centered stack drops in from above.
    card->present(target, center ? target + QPoint(0, -16) : target + QPoint(right ? 16 : -16, 0));
    if (soundEnabled() && !entry.silent)
        popup_style::playNotificationSound();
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

void NotificationStack::showPreview(const QString &skinSetting)
{
    if (!preview.isNull()) {
        removePinned(preview);
        preview->hide();
        preview->deleteLater();
    }
    NotificationHelper::Entry entry;
    entry.identity = QStringLiteral("fup.preview");
    entry.pkgId = QStringLiteral("com.example.messages");
    entry.pkgName = tr("Reynaldo San Juan", "notif.preview.sender");
    entry.msg = tr("Are you coming? I am already at the door.", "notif.preview.message");
    entry.postTime = QDateTime::currentMSecsSinceEpoch();
    entry.actions = {{0, tr("Reply", "notif.preview.reply"), true},
                     {1, tr("Mark as read", "notif.preview.mark_read"), false}};
    previewSkin = skinSetting;
    NotificationCard::Info info;
    info.appName = tr("Messages", "notif.preview.app");
    info.deviceName = tr("My phone", "notif.preview.device");
    info.skin = skinSetting;
    QPixmap icon(QStringLiteral(":/icon_mac"));
    if (icon.isNull())
        icon = QPixmap(QStringLiteral(":/phone"));
    auto *card = new NotificationCard(entry, icon, info, reduced());
    preview = card;
    connect(card, &NotificationCard::closed, this, [this, card]() {
        removePinned(card);
        card->deleteLater();
    });
    // Nothing is sent to a phone from the sample.
    connect(card, &NotificationCard::actionRequested, card, [card](const QString &, int, const QString &) {
        card->showActionResult(true, QString());
    });
    connect(card, &NotificationCard::sizeChanged, this, [this]() { relayout(); });
    card->setProperty("popupPending", true);
    addPinned(card);
    const QPoint target = card->pos();
    card->present(target, target + QPoint(0, -16));
    if (soundEnabled())
        popup_style::playNotificationSound();
}

void NotificationStack::snapshotSkins(const QString &dir)
{
    QDir().mkpath(dir);
    struct Sample { QString name; NotificationHelper::Entry entry; };
    QList<Sample> samples;
    auto base = []() {
        NotificationHelper::Entry e;
        e.identity = QStringLiteral("snap");
        e.pkgId = QStringLiteral("com.example.messages");
        e.pkgName = QStringLiteral("Reynaldo San Juan");
        e.postTime = QDateTime::currentMSecsSinceEpoch() - 4 * 60 * 1000;
        return e;
    };
    {
        Sample s{QStringLiteral("chat"), base()};
        s.entry.msg = QStringLiteral("Are you coming? I am already at the door, it is getting late and the film starts soon.");
        s.entry.actions = {{0, QStringLiteral("Reply"), true}, {1, QStringLiteral("Mark as read"), false}};
        samples.append(s);
    }
    {
        Sample s{QStringLiteral("otp"), base()};
        s.entry.pkgName = QStringLiteral("Instagram");
        s.entry.msg = QStringLiteral("559580 is your login code for Instagram.");
        s.entry.otp.code = QStringLiteral("559580");
        s.entry.otp.confidence = OtpConfidence::High;
        s.entry.postTime = QDateTime::currentMSecsSinceEpoch() - 5 * 1000;
        samples.append(s);
    }
    {
        Sample s{QStringLiteral("plain"), base()};
        s.entry.pkgName = QStringLiteral("Waze");
        s.entry.msg = QStringLiteral("Plan to leave at 4:26 p.m. for L1. Expected trip: 28 min.");
        samples.append(s);
    }
    QPixmap icon(QStringLiteral(":/icon_mac"));
    if (icon.isNull())
        icon = QPixmap(QStringLiteral(":/imgs/icon_mac"));
    for (const notification_skin::Skin &skin : notification_skin::all()) {
        for (const bool dark : {false, true}) {
            // The application palette decides the colors (a style sheet resets a widget palette).
            QPalette palette;
            palette.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xEC, 0xEC, 0xEC));
            palette.setColor(QPalette::WindowText, dark ? Qt::white : Qt::black);
            palette.setColor(QPalette::Highlight, QColor(0x0A, 0x84, 0xFF));
            qApp->setPalette(palette);
            for (const Sample &sample : samples) {
                NotificationCard::Info info;
                info.appName = QStringLiteral("Messages");
                info.deviceName = QStringLiteral("Redmi Note 11 Pro 5G");
                info.skin = skin.id;
                NotificationCard card(sample.entry, icon, info, true);
                card.show();
                QCoreApplication::processEvents();
                const QPixmap shot = card.grab();
                shot.save(QStringLiteral("%1/%2_%3_%4.png").arg(dir, skin.id, dark ? "dark" : "light", sample.name));
                card.hide();
            }
        }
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
    const popup_style::Corner corner = cornerFor();
    const bool center = corner == popup_style::Corner::TopCenter;
    const bool right = corner == popup_style::Corner::TopRight
                       || corner == popup_style::Corner::BottomRight;
    const bool top = corner == popup_style::Corner::TopRight
                     || corner == popup_style::Corner::TopLeft || center;
    int topMargin = popup_style::kMargin;
#ifdef Q_OS_MAC
    topMargin = 8;
#endif
    // The visible edge of a card sits at the margin; cards with a shadow have transparent pixels
    // around it (visualInset), which stick out of that line.
    auto insetOf = [](QWidget *w) {
        const auto *card = qobject_cast<NotificationCard *>(w);
        return card != nullptr ? card->visualInset() : 0;
    };
    auto xFor = [&](QWidget *w) {
        const int inset = insetOf(w);
        if (center)
            return area.center().x() - w->width() / 2;
        return right ? area.right() + 1 - popup_style::kMargin - (w->width() - inset)
                     : area.left() + popup_style::kMargin - inset;
    };
    int cursor = top ? area.top() + topMargin : area.bottom() + 1 - popup_style::kMargin;

    auto place = [&](QWidget *w, bool animated) {
        const int inset = insetOf(w);
        const int visible = w->height() - 2 * inset;
        const int y = top ? cursor - inset : cursor - visible - inset;
        const QPoint target(xFor(w), y);
        if (auto *card = qobject_cast<NotificationCard *>(w)) {
            if (animated)
                card->moveTo(target);
            else
                card->move(target);
        } else {
            w->move(target);
        }
        cursor += top ? visible + popup_style::kGap : -(visible + popup_style::kGap);
    };
    for (QWidget *w : items)
        place(w, w->isVisible());

    if (!queue.isEmpty()) {
        if (chip == nullptr)
            chip = new QueueChip();
        chip->setCount(queue.size());
        const int y = top ? cursor : cursor - chip->height();
        chip->move(center ? area.center().x() - chip->width() / 2
                          : right ? area.right() + 1 - popup_style::kMargin - chip->width()
                                  : area.left() + popup_style::kMargin, y);
        chip->show();
    } else {
        delete chip;
        chip = nullptr;
    }
}
