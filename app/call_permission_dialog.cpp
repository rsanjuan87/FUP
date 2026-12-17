#include "call_permission_dialog.h"

#include "Device.h"
#include "config.h"
#include "popup_style.h"

#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

namespace {
const char kPackage[] = "org.santech.fup";
}

QStringList CallPermissionDialog::permissions()
{
    return {QStringLiteral("android.permission.READ_PHONE_STATE"),
            QStringLiteral("android.permission.READ_CALL_LOG"),
            QStringLiteral("android.permission.READ_CONTACTS"),
            QStringLiteral("android.permission.ANSWER_PHONE_CALLS")};
}

QStringList CallPermissionDialog::commandLines()
{
    QStringList lines;
    for (const QString &permission : permissions())
        lines << QStringLiteral("adb shell pm grant %1 %2").arg(QLatin1String(kPackage), permission);
    return lines;
}

bool CallPermissionDialog::capabilitiesIncomplete(Device *device)
{
    if (device == nullptr)
        return false;
    const QJsonObject calls = device->phoneCapabilities().value("calls").toObject();
    if (calls.isEmpty())
        return false; // an old phone app without call support: nothing to grant
    return !(calls.value("state").toBool() && calls.value("number").toBool()
             && calls.value("contacts").toBool() && calls.value("answer").toBool());
}

bool CallPermissionDialog::shouldPrompt(Device *device, Config *config)
{
    if (device == nullptr || config == nullptr || !capabilitiesIncomplete(device))
        return false;
    const QString key = Config::uiSerialKey(device->id());
    return !config->uiSetting("calls/promptShown/" + key, false).toBool()
           && !config->uiSetting("calls/promptNever/" + key, false).toBool();
}

CallPermissionDialog::CallPermissionDialog(Device *d, Config *c, QWidget *parent)
    : QDialog(parent), device(d), config(c)
{
    setModal(false);
    setWindowModality(Qt::NonModal);
    setAttribute(Qt::WA_DeleteOnClose);
    const QString deviceName = d ? popup_style::sanitizePlain(d->model(), 60) : QString();
    setWindowTitle(tr("Allow call controls on %1?", "call.perm.title").arg(deviceName));

    auto *layout = new QVBoxLayout(this);
    auto *title = new QLabel(tr("Allow call controls on %1?", "call.perm.title").arg(deviceName), this);
    title->setTextFormat(Qt::PlainText);
    QFont titleFont = title->font();
    titleFont.setBold(true);
    title->setFont(titleFont);
    layout->addWidget(title);

    auto *body = new QLabel(tr("To see who is calling and to answer from this computer, FUP needs these Android permissions. FUP can grant them over USB with:",
                               "call.perm.body"), this);
    body->setTextFormat(Qt::PlainText);
    body->setWordWrap(true);
    layout->addWidget(body);

    // Selectable monospace text so the user can copy the commands.
    auto *commands = new QPlainTextEdit(this);
    commands->setReadOnly(true);
    commands->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    commands->setPlainText(commandLines().join(QLatin1Char('\n')));
    commands->setLineWrapMode(QPlainTextEdit::NoWrap);
    commands->setFixedHeight(QFontMetrics(commands->font()).lineSpacing() * 4 + 34);
    layout->addWidget(commands);

    resultLabel = new QLabel(this);
    resultLabel->setTextFormat(Qt::PlainText);
    resultLabel->setWordWrap(true);
    resultLabel->hide();
    layout->addWidget(resultLabel);

    auto *row = new QHBoxLayout();
    neverButton = new QPushButton(tr("Don't ask again", "call.perm.never"), this);
    laterButton = new QPushButton(tr("Not now", "call.perm.later"), this);
    grantButton = new QPushButton(tr("Grant permissions", "call.perm.grant"), this);
    grantButton->setDefault(true);
    row->addWidget(neverButton);
    row->addStretch(1);
    row->addWidget(laterButton);
    row->addWidget(grantButton);
    layout->addLayout(row);
    setMinimumWidth(800);

    // Shown once per device, whatever the answer.
    if (d != nullptr)
        c->setUiSetting("calls/promptShown/" + Config::uiSerialKey(d->id()), true);

    connect(neverButton, &QPushButton::clicked, this, [this]() {
        if (device)
            config->setUiSetting("calls/promptNever/" + Config::uiSerialKey(device->id()), true);
        close();
    });
    connect(laterButton, &QPushButton::clicked, this, &QWidget::close);
    connect(grantButton, &QPushButton::clicked, this, [this]() {
        grantButton->setEnabled(false);
        neverButton->setEnabled(false);
        resultLabel->hide();
        grantNext(0, QString());
    });
}

void CallPermissionDialog::grantNext(int index, QString firstError)
{
    const QStringList list = permissions();
    if (!device) {
        close();
        return;
    }
    if (index >= list.size()) {
        finish(firstError);
        return;
    }
    // Fixed constants only; nothing from the phone ever reaches this string.
    const QString shell = QStringLiteral("pm grant %1 %2").arg(QLatin1String(kPackage), list.at(index));
    QPointer<CallPermissionDialog> self(this);
    device->runInAdb(shell, [self, index, firstError](QProcess *process) {
        if (self.isNull())
            return;
        QString error = firstError;
        if (process->exitStatus() != QProcess::NormalExit || process->exitCode() != 0) {
            if (error.isEmpty())
                error = QString::fromUtf8(process->readAll()).trimmed().left(300);
            if (error.isEmpty())
                error = QStringLiteral("adb exit code %1").arg(process->exitCode());
        }
        self->grantNext(index + 1, error);
    });
}

void CallPermissionDialog::finish(const QString &error)
{
    grantButton->setEnabled(true);
    neverButton->setEnabled(true);
    resultLabel->show();
    if (error.isEmpty()) {
        resultLabel->setText(tr("Permissions granted.", "call.perm.ok"));
        // All four pm grant commands succeeded: wake the phone with the DUMP-protected `connect`
        // broadcast so it re-runs its handshake and registers its call monitor. Sent directly
        // (not through Device::sendWake) so the wake throttle cannot swallow it.
        if (device)
            device->requestAction(QStringLiteral("connect"));
        emit granted();
        QTimer::singleShot(1500, this, &QWidget::close);
    } else {
        // adb output is plain text from the device: shown as plain text.
        resultLabel->setText(tr("Android refused: %1. On the phone open Settings > Apps > FUP > Permissions and allow them there. If an option is greyed out, open the app menu and choose Allow restricted settings.",
                                "call.perm.fail").arg(popup_style::sanitizePlain(error, 300)));
        emit granted();
    }
    adjustSize();
}
