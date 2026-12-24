#include "device_status_widget.h"

#include "Device.h"
#include "popup_style.h"

#include <QCoreApplication>
#include <QEvent>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPushButton>

DeviceStatusWidget::Status DeviceStatusWidget::describe(Device *device)
{
    Status s;
    if (device == nullptr)
        return s;
    const bool ws = device->commandChannelUp();
    switch (device->pairingState()) {
    case Device::PairingState::Paired:
        if (ws) {
            s.label = QCoreApplication::translate("DeviceStatusWidget", "Connected", "pair.paired");
            s.iconPath = QStringLiteral(":/imgs/status/device.png");
            s.quiet = true;
        } else {
            s.label = QCoreApplication::translate("DeviceStatusWidget", "Paired, reconnecting...", "pair.down");
            s.tooltip = QCoreApplication::translate("DeviceStatusWidget", "The phone is paired but the live connection is down. FUP is retrying.", "pair.down.tip");
            s.iconPath = QStringLiteral(":/imgs/status/offline.png");
            s.actionText = QCoreApplication::translate("DeviceStatusWidget", "Pair again", "pair.action.repair");
            s.action = Action::PairAgain;
            break;
        }
        s.actionText = QCoreApplication::translate("DeviceStatusWidget", "Unpair", "pair.action.unpair");
        s.action = Action::Unpair;
        break;
    case Device::PairingState::Pending:
        s.label = QCoreApplication::translate("DeviceStatusWidget", "Pairing...", "pair.pending");
        s.tooltip = QCoreApplication::translate("DeviceStatusWidget", "Waiting for the phone to confirm. Keep it connected and unlocked.", "pair.pending.tip");
        s.iconPath = QStringLiteral(":/imgs/notif_warn.png");
        s.actionText = QCoreApplication::translate("DeviceStatusWidget", "Pair again", "pair.action.repair");
        s.action = Action::PairAgain;
        break;
    case Device::PairingState::Unpaired:
        s.label = QCoreApplication::translate("DeviceStatusWidget", "Not paired", "pair.unpaired");
        s.tooltip = QCoreApplication::translate("DeviceStatusWidget", "Notifications from this phone are not shown until it is paired.", "pair.unpaired.tip");
        s.iconPath = QStringLiteral(":/imgs/status/unauthorized.png");
        s.actionText = QCoreApplication::translate("DeviceStatusWidget", "Pair this phone", "pair.action.pair");
        s.action = Action::Pair;
        break;
    case Device::PairingState::Legacy:
        s.label = QCoreApplication::translate("DeviceStatusWidget", "Old phone app (limited)", "pair.legacy");
        s.tooltip = QCoreApplication::translate("DeviceStatusWidget", "Update the FUP app on the phone to get notification buttons and call controls.", "pair.legacy.tip");
        s.iconPath = QStringLiteral(":/imgs/status/permissions.png");
        break;
    }
    return s;
}

QString DeviceStatusWidget::trayLine(Device *device)
{
    if (device == nullptr)
        return QString();
    // The model comes from adb output: plain text, and '&' must not become a mnemonic.
    QString model = popup_style::sanitizePlain(device->model(), 60);
    model.replace(QLatin1Char('&'), QLatin1String("&&"));
    return QCoreApplication::translate("DeviceStatusWidget", "%1 - %2", "pair.line")
        .arg(model, describe(device).label);
}

DeviceStatusWidget::DeviceStatusWidget(QWidget *parent) : QWidget(parent)
{
    // 28 px is the minimum; the strip grows with a larger system font.
    setMinimumHeight(28);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(6, 0, 6, 0);
    layout->setSpacing(6);
    iconLabel = new QLabel(this);
    iconLabel->setFixedSize(16, 16);
    iconLabel->setScaledContents(true);
    textLabel = new QLabel(this);
    textLabel->setTextFormat(Qt::PlainText);
    textLabel->setMinimumWidth(0);
    actionButton = new QPushButton(this);
    actionButton->setFocusPolicy(Qt::TabFocus);
    layout->addWidget(iconLabel);
    layout->addWidget(textLabel, 1);
    layout->addWidget(actionButton);
    connect(actionButton, &QPushButton::clicked, this, [this]() { onAction(); });
    refresh();
}

Device *DeviceStatusWidget::device() const
{
    return current.data();
}

void DeviceStatusWidget::setDevice(Device *device)
{
    if (current == device)
        return;
    if (current)
        disconnect(current.data(), &Device::pairingChanged, this, nullptr);
    current = device;
    if (current)
        connect(current.data(), &Device::pairingChanged, this, [this]() { refresh(); });
    refresh();
}

void DeviceStatusWidget::refresh()
{
    if (!current) {
        setVisible(false);
        return;
    }
    const Status s = describe(current);
    setVisible(true);
    iconLabel->setPixmap(QPixmap(s.iconPath));
    textLabel->setText(s.label);
    setToolTip(s.tooltip);
    // Quiet when all is well; otherwise the normal text color plus the icon (not color alone).
    QPalette p = palette();
    if (s.quiet)
        p.setColor(QPalette::WindowText, popup_style::secondaryText(palette()));
    textLabel->setPalette(p);
    action = s.action;
    actionButton->setVisible(s.action != Action::None);
    actionButton->setText(s.actionText);
    setAccessibleName(s.label);
}

void DeviceStatusWidget::onAction()
{
    if (!current)
        return;
    switch (action) {
    case Action::Unpair:
        current->unpair();
        break;
    case Action::PairAgain:
    case Action::Pair:
        current->pairFromUser();
        break;
    case Action::None:
        break;
    }
}
