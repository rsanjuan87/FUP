#include "wifi_pairing.h"

#include "pairing_auth.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QHostInfo>
#include <QNetworkInterface>
#include <QRandomGenerator>

WifiPairing::WifiPairing(QObject *parent) : QObject(parent)
{
    connect(&socket, &QUdpSocket::readyRead, this, &WifiPairing::onDatagram);
}

void WifiPairing::setEnabled(bool enabled, const QString &hostName, quint16 httpPort, quint16 wsPort)
{
    name = hostName.left(64);
    http = httpPort;
    ws = wsPort;
    if (enabled == on)
        return;
    on = enabled;
    if (on) {
        if (!socket.bind(QHostAddress::AnyIPv4, kDiscoveryPort,
                         QAbstractSocket::ShareAddress | QAbstractSocket::ReuseAddressHint))
            qWarning() << "Wi-Fi discovery is not available:" << socket.errorString();
    } else {
        socket.close();
        closeWindow();
    }
}

QString WifiPairing::openWindow()
{
    // Uniform 6 digits from the system CSPRNG.
    currentCode = QStringLiteral("%1").arg(QRandomGenerator::system()->bounded(1000000), 6, 10,
                                           QLatin1Char('0'));
    opened.restart();
    isOpen = true;
    attempts = 0;
    emit windowChanged();
    return currentCode;
}

void WifiPairing::closeWindow()
{
    if (!isOpen)
        return;
    isOpen = false;
    currentCode.clear();
    emit windowChanged();
}

bool WifiPairing::windowOpen() const
{
    return isOpen && opened.isValid() && opened.elapsed() < kCodeLifetimeMs;
}

int WifiPairing::secondsLeft() const
{
    if (!windowOpen())
        return 0;
    return static_cast<int>((kCodeLifetimeMs - opened.elapsed() + 999) / 1000);
}

bool WifiPairing::consume(const QString &presented)
{
    if (!windowOpen())
        return false;
    const bool ok = PairingAuth::constantTimeEquals(presented, currentCode);
    if (ok) {
        closeWindow();
        return true;
    }
    if (++attempts >= kMaxAttempts)
        closeWindow();
    return false;
}

QStringList WifiPairing::lanAddresses()
{
    QStringList out;
    for (const QNetworkInterface &iface : QNetworkInterface::allInterfaces()) {
        if (!(iface.flags() & QNetworkInterface::IsUp) || !(iface.flags() & QNetworkInterface::IsRunning)
                || (iface.flags() & QNetworkInterface::IsLoopBack))
            continue;
        for (const QNetworkAddressEntry &entry : iface.addressEntries()) {
            const QHostAddress ip = entry.ip();
            if (ip.protocol() == QAbstractSocket::IPv4Protocol && !ip.isLoopback())
                out << ip.toString();
        }
    }
    return out;
}

void WifiPairing::onDatagram()
{
    while (socket.hasPendingDatagrams()) {
        QByteArray data;
        data.resize(static_cast<int>(qMin<qint64>(socket.pendingDatagramSize(), 64)));
        QHostAddress from;
        quint16 port = 0;
        socket.readDatagram(data.data(), data.size(), &from, &port);
        if (!on || data != "FUP?")
            continue;
        // Only the name and the ports: nothing secret, and the pairing code is never sent.
        QJsonObject reply;
        reply.insert("fup", 1);
        reply.insert("name", name);
        reply.insert("port", static_cast<int>(http));
        reply.insert("ws", static_cast<int>(ws));
        socket.writeDatagram(QJsonDocument(reply).toJson(QJsonDocument::Compact), from, port);
    }
}

QString WifiPairing::hostName()
{
    QString name = QHostInfo::localHostName();
    if (!name.isEmpty() && !name.contains(QLatin1Char('.')))
        name += QStringLiteral(".local");
    return name;
}
