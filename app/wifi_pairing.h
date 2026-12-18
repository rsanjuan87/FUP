#ifndef WIFI_PAIRING_H
#define WIFI_PAIRING_H

#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QUdpSocket>

/// Pairing of phones over the local network (no adb). Holds a short-lived 6 digit code and
/// answers the phone's UDP discovery broadcast. Nothing here is active unless LAN mode is on.
class WifiPairing : public QObject
{
    Q_OBJECT
public:
    static constexpr quint16 kDiscoveryPort = 44335;
    static constexpr int kCodeLifetimeMs = 120000;
    static constexpr int kMaxAttempts = 5;

    explicit WifiPairing(QObject *parent = nullptr);

    /// Starts or stops answering discovery datagrams.
    void setEnabled(bool enabled, const QString &hostName, quint16 httpPort, quint16 wsPort);
    bool enabled() const { return on; }

    /// Opens a pairing window and returns the new code.
    QString openWindow();
    void closeWindow();
    bool windowOpen() const;
    QString code() const { return windowOpen() ? currentCode : QString(); }
    int secondsLeft() const;

    /// Checks a code presented by a phone. Wrong codes count; after kMaxAttempts the window
    /// closes. A good code is consumed (one phone per code).
    bool consume(const QString &presented);

    /// IPv4 addresses of this computer that a phone on the same Wi-Fi can reach.
    static QStringList lanAddresses();
    /// Network name of this computer, e.g. "MacBook-Air-de-San.local".
    static QString hostName();

signals:
    void windowChanged();

private:
    void onDatagram();

    QUdpSocket socket;
    bool on = false;
    QString name;
    quint16 http = 0;
    quint16 ws = 0;
    QString currentCode;
    QElapsedTimer opened;
    bool isOpen = false;
    int attempts = 0;
};

#endif // WIFI_PAIRING_H
