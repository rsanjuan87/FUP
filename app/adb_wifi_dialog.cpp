#include "adb_wifi_dialog.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QTimer>
#include <QVBoxLayout>

#include <functional>

namespace {

const QRegularExpression &endpointPattern()
{
    static const QRegularExpression pattern(
        QRegularExpression::anchoredPattern(QStringLiteral("\\d{1,3}(\\.\\d{1,3}){3}:\\d{1,5}")));
    return pattern;
}

/// Lines of `adb mdns services` for `kind` (e.g. _adb-tls-connect._tcp) on `host`: "ip:port".
QStringList servicesFor(const QString &output, const QString &kind, const QString &host)
{
    QStringList found;
    for (const QString &line : output.split(QLatin1Char('\n'))) {
        const QStringList parts = line.simplified().split(QLatin1Char(' '));
        if (parts.size() < 3 || parts.at(1) != kind)
            continue;
        const QString endpoint = parts.at(2);
        if (endpointPattern().match(endpoint).hasMatch() && endpoint.section(QLatin1Char(':'), 0, 0) == host)
            found << endpoint;
    }
    return found;
}

} // namespace

AdbWifiDialog::AdbWifiDialog(const QString &adbPath, const QString &phoneAddress,
                             const QString &deviceName, QWidget *parent)
    : QDialog(parent), adb(adbPath), phone(phoneAddress)
{
    setWindowTitle(tr("adb is needed", "adbwifi.title"));
    setModal(true);
    auto *layout = new QVBoxLayout(this);

    auto *intro = new QLabel(this);
    intro->setTextFormat(Qt::PlainText);
    intro->setText(tr("%1 is connected to FUP over Wi-Fi only. Opening its apps in windows needs adb, "
                      "which is not connected. Connect adb over Wi-Fi, or plug the phone in with USB.",
                      "adbwifi.intro").arg(deviceName));
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto *autoLabel = new QLabel(tr("FUP can try to connect to the phone now (adb port %1). This works when the "
                                    "phone was connected with USB before, or has Wireless debugging on.",
                                    "adbwifi.auto").arg(kTcpipPort), this);
    autoLabel->setWordWrap(true);
    layout->addWidget(autoLabel);
    connectButton = new QPushButton(tr("Connect adb over Wi-Fi", "adbwifi.connect"), this);
    layout->addWidget(connectButton);

    auto *pairLabel = new QLabel(tr("Or pair with a code: on the phone open Developer options > Wireless debugging > "
                                    "Pair device with pairing code, then type the address and code it shows.",
                                    "adbwifi.pair.help"), this);
    pairLabel->setWordWrap(true);
    layout->addWidget(pairLabel);
    auto *form = new QFormLayout;
    pairAddress = new QLineEdit(this);
    pairAddress->setPlaceholderText(QStringLiteral("192.168.1.20:37000"));
    pairCode = new QLineEdit(this);
    pairCode->setMaxLength(6);
    pairCode->setPlaceholderText(QStringLiteral("123456"));
    form->addRow(tr("Pairing address", "adbwifi.pair.address"), pairAddress);
    form->addRow(tr("Pairing code", "adbwifi.pair.code"), pairCode);
    layout->addLayout(form);
    pairButton = new QPushButton(tr("Pair and connect", "adbwifi.pair"), this);
    layout->addWidget(pairButton);

    status = new QLabel(this);
    status->setWordWrap(true);
    status->setTextFormat(Qt::PlainText);
    layout->addWidget(status);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(connectButton, &QPushButton::clicked, this, &AdbWifiDialog::connectAutomatically);
    connect(pairButton, &QPushButton::clicked, this, &AdbWifiDialog::pairWithCode);
    discoverServices();
}

void AdbWifiDialog::runAdb(const QStringList &args, std::function<void(int, const QString &)> done)
{
    auto *process = new QProcess(this);
    QPointer<AdbWifiDialog> self(this);
    connect(process, &QProcess::errorOccurred, this, [process, done, self](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && !self.isNull()) {
            done(-1, QString());
            process->deleteLater();
        }
    });
    connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [process, done](int code, QProcess::ExitStatus) {
        done(code, QString::fromUtf8(process->readAllStandardOutput() + process->readAllStandardError()));
        process->deleteLater();
    });
    QTimer::singleShot(30000, process, [process]() {
        if (process->state() != QProcess::NotRunning)
            process->kill();
    });
    process->start(adb, args);
}

void AdbWifiDialog::setStatus(const QString &text, bool error)
{
    status->setText(text);
    status->setStyleSheet(error ? QStringLiteral("color: #c0392b;") : QString());
}

void AdbWifiDialog::setBusy(bool busy)
{
    connectButton->setEnabled(!busy);
    pairButton->setEnabled(!busy);
}

void AdbWifiDialog::discoverServices()
{
    if (phone.isEmpty())
        return;
    runAdb({QStringLiteral("mdns"), QStringLiteral("services")}, [this](int, const QString &output) {
        connectServices = servicesFor(output, QStringLiteral("_adb-tls-connect._tcp"), phone);
        const QStringList pairing = servicesFor(output, QStringLiteral("_adb-tls-pairing._tcp"), phone);
        if (!pairing.isEmpty() && pairAddress->text().isEmpty())
            pairAddress->setText(pairing.first());
    });
}

void AdbWifiDialog::connectAutomatically()
{
    QStringList targets;
    if (!phone.isEmpty())
        targets << QStringLiteral("%1:%2").arg(phone).arg(kTcpipPort);
    targets << connectServices;
    if (targets.isEmpty()) {
        setStatus(tr("FUP does not know the phone's address yet. Pair with a code instead.", "adbwifi.noaddress"), true);
        return;
    }
    setBusy(true);
    setStatus(tr("Connecting...", "adbwifi.connecting"));
    tryTargets(targets);
}

void AdbWifiDialog::tryTargets(QStringList targets)
{
    if (targets.isEmpty()) {
        setBusy(false);
        setStatus(tr("Could not connect. Plug the phone in with USB once (FUP then opens adb port %1), or pair "
                     "with a code.", "adbwifi.failed").arg(kTcpipPort), true);
        return;
    }
    const QString target = targets.takeFirst();
    runAdb({QStringLiteral("connect"), target}, [this, target, targets](int, const QString &output) {
        const bool ok = output.contains(QStringLiteral("connected to"))
                        && !output.contains(QStringLiteral("failed")) && !output.contains(QStringLiteral("cannot"));
        if (!ok) {
            tryTargets(targets);
            return;
        }
        setBusy(false);
        setStatus(tr("Connected to %1. The phone will appear in FUP in a few seconds.", "adbwifi.connected").arg(target));
        QTimer::singleShot(2500, this, &QDialog::accept);
    });
}

void AdbWifiDialog::pairWithCode()
{
    const QString address = pairAddress->text().trimmed();
    const QString code = pairCode->text().trimmed();
    static const QRegularExpression codePattern(QRegularExpression::anchoredPattern(QStringLiteral("\\d{6}")));
    if (!endpointPattern().match(address).hasMatch() || !codePattern.match(code).hasMatch()) {
        setStatus(tr("Enter the pairing address (for example 192.168.1.20:37000) and the 6-digit code.",
                     "adbwifi.pair.invalid"), true);
        return;
    }
    setBusy(true);
    setStatus(tr("Pairing...", "adbwifi.pairing"));
    runAdb({QStringLiteral("pair"), address, code}, [this](int, const QString &output) {
        if (!output.contains(QStringLiteral("Successfully paired"))) {
            setBusy(false);
            setStatus(tr("Pairing failed. Check the address and code shown on the phone.", "adbwifi.pair.failed"), true);
            return;
        }
        // Paired: Wireless debugging now advertises its connect port.
        runAdb({QStringLiteral("mdns"), QStringLiteral("services")}, [this](int, const QString &services) {
            connectServices = servicesFor(services, QStringLiteral("_adb-tls-connect._tcp"), phone);
            connectAutomatically();
        });
    });
}
