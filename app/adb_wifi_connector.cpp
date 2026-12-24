#include "adb_wifi_connector.h"

#include <QDebug>
#include <QHostAddress>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>

#include <memory>

namespace {

const QRegularExpression &endpointPattern()
{
    static const QRegularExpression pattern(
        QRegularExpression::anchoredPattern(QStringLiteral("\\d{1,3}(\\.\\d{1,3}){3}:\\d{1,5}")));
    return pattern;
}

} // namespace

AdbWifiConnector::AdbWifiConnector(const QString &adbPath, const QString &phoneAddress, QObject *parent)
    : QObject(parent), adb(adbPath), phone(phoneAddress)
{
}

bool AdbWifiConnector::validHost(const QString &host)
{
    QHostAddress address;
    return address.setAddress(host) && address.protocol() == QAbstractSocket::IPv4Protocol
           && !address.isNull() && !address.isLoopback() && !address.isMulticast() && host == address.toString();
}

QStringList AdbWifiConnector::servicesFor(const QString &output, const QString &kind, const QString &host)
{
    QStringList found;
    for (const QString &line : output.split(QLatin1Char('\n'))) {
        const QStringList parts = line.simplified().split(QLatin1Char(' '));
        if (parts.size() < 3 || parts.at(1) != kind)
            continue;
        const QString endpoint = parts.at(2);
        if (endpointPattern().match(endpoint).hasMatch()
            && (host.isEmpty() || endpoint.section(QLatin1Char(':'), 0, 0) == host))
            found << endpoint;
    }
    return found;
}

bool AdbWifiConnector::alreadyConnected(const QString &devicesOutput, const QString &mdnsOutput, const QString &host)
{
    QStringList online;
    for (const QString &line : devicesOutput.split(QLatin1Char('\n'))) {
        const QStringList parts = line.simplified().split(QLatin1Char(' '));
        if (parts.size() >= 2 && parts.at(1) == QLatin1String("device"))
            online << parts.at(0);
    }
    for (const QString &serial : online)
        if (serial.startsWith(host + QLatin1Char(':')))
            return true;
    for (const QString &line : mdnsOutput.split(QLatin1Char('\n'))) {
        const QStringList parts = line.simplified().split(QLatin1Char(' '));
        if (parts.size() >= 3 && parts.at(1) == QLatin1String("_adb-tls-connect._tcp")
            && parts.at(2).section(QLatin1Char(':'), 0, 0) == host
            && online.contains(parts.at(0) + QStringLiteral("._adb-tls-connect._tcp")))
            return true;
    }
    return false;
}

QStringList AdbWifiConnector::offlineSerials(const QString &devicesOutput, const QString &host)
{
    QStringList found;
    for (const QString &line : devicesOutput.split(QLatin1Char('\n'))) {
        const QStringList parts = line.simplified().split(QLatin1Char(' '));
        if (parts.size() >= 2 && parts.at(1) == QLatin1String("offline") && parts.at(0).startsWith(host + QLatin1Char(':')))
            found << parts.at(0);
    }
    return found;
}

bool AdbWifiConnector::connectSucceeded(const QString &output)
{
    return output.contains(QStringLiteral("connected to")) && !output.contains(QStringLiteral("failed"))
           && !output.contains(QStringLiteral("cannot"));
}

void AdbWifiConnector::start()
{
    if (active)
        return;
    active = true;
    if (adb.isEmpty() || !validHost(phone)) {
        QTimer::singleShot(0, this, [this]() { finish(false, QString()); });
        return;
    }
    // Never open a second transport to a phone adb already has.
    runAdb({QStringLiteral("devices")}, [this](const QString &devices) {
        runAdb({QStringLiteral("mdns"), QStringLiteral("services")}, [this, devices](const QString &mdns) {
            if (alreadyConnected(devices, mdns, phone)) {
                finish(true, phone);
                return;
            }
            const QStringList stale = offlineSerials(devices, phone);
            if (!stale.isEmpty()) {
                runAdb({QStringLiteral("disconnect"), stale.first()}, [this](const QString &) {
                    tryTargets(firstTargets());
                });
                return;
            }
            tryTargets(firstTargets());
        });
    });
}

QStringList AdbWifiConnector::firstTargets() const
{
    QStringList targets;
    if (preferredPort > 0 && preferredPort < 65536 && preferredPort != kTcpipPort)
        targets << QStringLiteral("%1:%2").arg(phone).arg(preferredPort);
    targets << QStringLiteral("%1:%2").arg(phone).arg(kTcpipPort);
    return targets;
}

void AdbWifiConnector::runAdb(const QStringList &args, std::function<void(const QString &)> done)
{
    auto *process = new QProcess(this);
    QPointer<AdbWifiConnector> self(this);
    auto finishedOnce = std::make_shared<bool>(false);
    auto complete = [process, done, self, finishedOnce](const QString &output) {
        if (*finishedOnce)
            return;
        *finishedOnce = true;
        process->deleteLater();
        if (!self.isNull())
            done(output);
    };
    connect(process, &QProcess::errorOccurred, this, [complete](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            complete(QString());
    });
    connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [process, complete](int, QProcess::ExitStatus) {
        complete(QString::fromUtf8(process->readAllStandardOutput() + process->readAllStandardError()));
    });
    // A phone that does not answer must not hold the run for long.
    QTimer::singleShot(12000, process, [process]() {
        if (process->state() != QProcess::NotRunning)
            process->kill();
    });
    process->start(adb, args);
}

void AdbWifiConnector::tryTargets(QStringList targets)
{
    if (targets.isEmpty()) {
        if (mdnsTried) {
            finish(false, QString());
            return;
        }
        // Nothing at port 5555: look for the port that Wireless debugging advertises.
        mdnsTried = true;
        runAdb({QStringLiteral("mdns"), QStringLiteral("services")}, [this](const QString &output) {
            const QStringList services = servicesFor(output, QStringLiteral("_adb-tls-connect._tcp"), phone);
            if (services.isEmpty())
                finish(false, QString());
            else
                tryTargets(services);
        });
        return;
    }
    const QString target = targets.takeFirst();
    runAdb({QStringLiteral("connect"), target}, [this, target, targets](const QString &output) {
        qInfo() << "adb wifi: connect" << target << "->" << output.simplified();
        if (connectSucceeded(output))
            finish(true, target);
        else
            tryTargets(targets);
    });
}

void AdbWifiConnector::finish(bool ok, const QString &target)
{
    active = false;
    mdnsTried = false;
    emit finished(ok, target);
}
