#include "adb_wifi_dialog.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QProcess>
#include <QPixmap>
#include <QPushButton>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTimer>
#include <QVBoxLayout>

#include <functional>

#include "adb_wifi_connector.h"
#include "adb_wifi_connector.h"
#include "qrcodegen.hpp"

namespace {

const QRegularExpression &endpointPattern()
{
    static const QRegularExpression pattern(
        QRegularExpression::anchoredPattern(QStringLiteral("\\d{1,3}(\\.\\d{1,3}){3}:\\d{1,5}")));
    return pattern;
}

QStringList servicesFor(const QString &output, const QString &kind, const QString &host)
{
    return AdbWifiConnector::servicesFor(output, kind, host);
}

/// Random token from an unambiguous alphabet.
QString randomToken(int length)
{
    static const QString alphabet = QStringLiteral("abcdefghijkmnpqrstuvwxyz23456789");
    QString token;
    for (int i = 0; i < length; ++i)
        token += alphabet.at(int(QRandomGenerator::system()->bounded(alphabet.size())));
    return token;
}

/// QR code of `text` as a black on white pixmap with a 4 module quiet zone.
QPixmap qrPixmap(const QString &text, int modulePx)
{
    const qrcodegen::QrCode qr = qrcodegen::QrCode::encodeText(text.toUtf8().constData(), qrcodegen::QrCode::Ecc::MEDIUM);
    const int border = 4;
    const int side = (qr.getSize() + border * 2) * modulePx;
    QImage image(side, side, QImage::Format_RGB32);
    image.fill(Qt::white);
    for (int y = 0; y < qr.getSize(); ++y)
        for (int x = 0; x < qr.getSize(); ++x)
            if (qr.getModule(x, y))
                for (int dy = 0; dy < modulePx; ++dy)
                    for (int dx = 0; dx < modulePx; ++dx)
                        image.setPixel((x + border) * modulePx + dx, (y + border) * modulePx + dy, qRgb(0, 0, 0));
    return QPixmap::fromImage(image);
}

QStringList onlineSerials(const QString &devicesOutput)
{
    QStringList serials;
    for (const QString &line : devicesOutput.split(QLatin1Char('\n'))) {
        const QStringList parts = line.simplified().split(QLatin1Char(' '));
        if (parts.size() >= 2 && parts.at(1) == QLatin1String("device"))
            serials << parts.at(0);
    }
    return serials;
}

} // namespace

AdbWifiDialog::AdbWifiDialog(const QString &adbPath, const QString &phoneAddress,
                             const QString &deviceName, QWidget *parent, int preferredPort)
    : QDialog(parent), adb(adbPath), phone(phoneAddress), preferredPort(preferredPort)
{
    const bool generic = deviceName.isEmpty();
    setWindowTitle(generic ? tr("Connect adb over Wi-Fi", "adbwifi.connect") : tr("adb is needed", "adbwifi.title"));
    setModal(true);
    auto *layout = new QVBoxLayout(this);

    if (!generic) {
        auto *intro = new QLabel(tr("%1 is connected to FUP over Wi-Fi only. Opening its apps in windows needs adb, "
                                    "which is not connected. Connect adb over Wi-Fi, or plug the phone in with USB.",
                                    "adbwifi.intro").arg(deviceName), this);
        intro->setTextFormat(Qt::PlainText);
        intro->setWordWrap(true);
        layout->addWidget(intro);
    }
    connectButton = new QPushButton(tr("Connect adb over Wi-Fi", "adbwifi.connect"), this);
    layout->addWidget(connectButton);

    auto *qrIntro = new QLabel(tr("Scan with Wireless debugging > Pair with QR code", "adbwifi.qr.help"), this);
    qrIntro->setWordWrap(true);
    layout->addWidget(qrIntro);
    qrLabel = new QLabel(this);
    qrLabel->setAlignment(Qt::AlignCenter);
    qrLabel->setAccessibleName(tr("Pairing QR code", "adbwifi.qr.name"));
    layout->addWidget(qrLabel);

    auto *pairLabel = new QLabel(tr("Or pair with a code", "adbwifi.pair.help"), this);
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

    auto *buttons = new QDialogButtonBox(this);
    buttons->addButton(tr("Close", "adbwifi.close"), QDialogButtonBox::RejectRole);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(connectButton, &QPushButton::clicked, this, &AdbWifiDialog::connectAutomatically);
    connect(pairButton, &QPushButton::clicked, this, &AdbWifiDialog::pairWithCode);
    discoverServices();
    startQrPairing();
}

void AdbWifiDialog::startQrPairing()
{
    qrName = QStringLiteral("FUP-") + randomToken(8);
    qrPassword = randomToken(10);
    qrLabel->setPixmap(qrPixmap(QStringLiteral("WIFI:T:ADB;S:%1;P:%2;;").arg(qrName, qrPassword), 5));
    qrPairing = false;
    if (qrTimer == nullptr) {
        qrTimer = new QTimer(this);
        qrTimer->setInterval(1500);
        connect(qrTimer, &QTimer::timeout, this, &AdbWifiDialog::pollQrService);
    }
    qrTimer->start();
}

void AdbWifiDialog::pollQrService()
{
    if (qrPairing)
        return;
    qrPairing = true;
    const QString name = qrName;
    const QString password = qrPassword;
    runAdb({QStringLiteral("mdns"), QStringLiteral("services")}, [this, name, password](int, const QString &output) {
        QString endpoint;
        for (const QString &line : output.split(QLatin1Char('\n'))) {
            const QStringList parts = line.simplified().split(QLatin1Char(' '));
            if (parts.size() >= 3 && parts.at(0) == name && parts.at(1) == QLatin1String("_adb-tls-pairing._tcp")
                && endpointPattern().match(parts.at(2)).hasMatch()) {
                endpoint = parts.at(2);
                break;
            }
        }
        if (endpoint.isEmpty()) {
            qrPairing = false;
            return;
        }
        qrTimer->stop();
        setBusy(true);
        setStatus(tr("QR code scanned. Pairing...", "adbwifi.qr.pairing"));
        pairThenConnect(endpoint, password, true);
    });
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
    // Without a known phone every advertised service is listed (menu entry "Connect adb over Wi-Fi").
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
    if (!phone.isEmpty()) {
        if (preferredPort > 0 && preferredPort != kTcpipPort)
            targets << QStringLiteral("%1:%2").arg(phone).arg(preferredPort);
        targets << QStringLiteral("%1:%2").arg(phone).arg(kTcpipPort);
    }
    targets << connectServices;
    if (targets.isEmpty()) {
        setStatus(tr("FUP does not know the phone's address yet. Pair with a code instead.", "adbwifi.noaddress"), true);
        return;
    }
    setBusy(true);
    setStatus(tr("Connecting...", "adbwifi.connecting"));
    // Never open a second transport to a phone adb already has (adb would drop one of them).
    runAdb({QStringLiteral("devices")}, [this, targets](int, const QString &devices) {
        runAdb({QStringLiteral("mdns"), QStringLiteral("services")}, [this, targets, devices](int, const QString &mdns) {
            if (!phone.isEmpty() && AdbWifiConnector::alreadyConnected(devices, mdns, phone)) {
                setBusy(false);
                setStatus(tr("Connected. The phone will appear in FUP in a few seconds.", "adbwifi.connected.any"));
                QTimer::singleShot(2000, this, &QDialog::accept);
                return;
            }
            tryTargets(targets);
        });
    });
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
        lastTarget = target;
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
    pairThenConnect(address, code, false);
}

void AdbWifiDialog::pairThenConnect(const QString &endpoint, const QString &secret, bool fromQr)
{
    // Serials already online, to tell the phone that appears after pairing from the others.
    runAdb({QStringLiteral("devices")}, [this, endpoint, secret, fromQr](int, const QString &devices) {
        const QStringList before = onlineSerials(devices);
        runAdb({QStringLiteral("pair"), endpoint, secret},
               [this, endpoint, before, fromQr](int, const QString &paired) {
            if (!paired.contains(QStringLiteral("Successfully paired"))) {
                setBusy(false);
                if (fromQr) {
                    setStatus(tr("Pairing failed. Scan the new QR code again.", "adbwifi.qr.failed"), true);
                    startQrPairing();
                } else {
                    setStatus(tr("Pairing failed. Check the address and code shown on the phone.",
                                 "adbwifi.pair.failed"), true);
                }
                return;
            }
            const QString host = endpoint.section(QLatin1Char(':'), 0, 0);
            if (phone.isEmpty())
                phone = host;
            setStatus(tr("Paired. Connecting...", "adbwifi.paired"));
            awaitConnection(host, before, 12);
        });
    });
}

void AdbWifiDialog::awaitConnection(const QString &host, const QStringList &before, int attemptsLeft)
{
    // After pairing adb connects to the phone by itself once mDNS shows it; help it with `adb connect`
    // and finish as soon as a new device is online. A late answer is not an error.
    runAdb({QStringLiteral("devices")}, [this, host, before, attemptsLeft](int, const QString &devices) {
        for (const QString &serial : onlineSerials(devices)) {
            if (!before.contains(serial) || serial.startsWith(host + QLatin1Char(':'))) {
                setBusy(false);
                setStatus(tr("Connected. The phone will appear in FUP in a few seconds.", "adbwifi.connected.any"));
                QTimer::singleShot(2000, this, &QDialog::accept);
                return;
            }
        }
        if (attemptsLeft <= 0) {
            setBusy(false);
            setStatus(tr("Paired, but the phone did not connect. Try Connect adb over Wi-Fi.", "adbwifi.paired.noconnect"),
                      true);
            return;
        }
        runAdb({QStringLiteral("mdns"), QStringLiteral("services")},
               [this, host, before, attemptsLeft](int, const QString &services) {
            const QStringList targets = servicesFor(services, QStringLiteral("_adb-tls-connect._tcp"), host);
            auto next = [this, host, before, attemptsLeft]() {
                QTimer::singleShot(1000, this, [this, host, before, attemptsLeft]() {
                    awaitConnection(host, before, attemptsLeft - 1);
                });
            };
            if (targets.isEmpty()) {
                next();
                return;
            }
            runAdb({QStringLiteral("connect"), targets.first()}, [next](int, const QString &) { next(); });
        });
    });
}
