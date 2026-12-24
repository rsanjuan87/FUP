#ifndef ADB_WIFI_CONNECTOR_H
#define ADB_WIFI_CONNECTOR_H

#include <QObject>
#include <QStringList>

#include <functional>

/// Tries to bring adb to a phone that is only linked over FUP Wi-Fi: `adb connect <phone>:5555`
/// (open after `adb tcpip`), then every `_adb-tls-connect._tcp` service of Wireless debugging that
/// `adb mdns services` shows for that phone. One run at a time; nothing is shell-parsed.
class AdbWifiConnector : public QObject
{
    Q_OBJECT
public:
    AdbWifiConnector(const QString &adbPath, const QString &phoneAddress, QObject *parent = nullptr);

    /// Port that `adb tcpip` opens on the phone while it is connected by USB.
    static constexpr int kTcpipPort = 5555;

    /// The phone address comes from the network: only a plain IPv4 address goes to adb.
    static bool validHost(const QString &host);
    /// Lines of `adb mdns services` of `kind` (e.g. _adb-tls-connect._tcp) on `host`: "ip:port".
    static QStringList servicesFor(const QString &output, const QString &kind, const QString &host);
    /// True when the phone at `host` is already online in adb: as "host:port" or through Wireless debugging
    /// ("<mdns name>._adb-tls-connect._tcp"). A second `adb connect` to the same phone makes adb drop one of
    /// the two transports (offline), which breaks scrcpy.
    static bool alreadyConnected(const QString &devicesOutput, const QString &mdnsOutput, const QString &host);
    /// "host:port" serials of `host` that adb lists as offline (stale transports).
    static QStringList offlineSerials(const QString &devicesOutput, const QString &host);
    /// True when the output of `adb connect` says the connection is up.
    static bool connectSucceeded(const QString &output);

    /// Port that worked last time for this phone (Wireless debugging changes it); tried before 5555.
    void setPreferredPort(int port) { preferredPort = port; }
    bool running() const { return active; }
    void start();

signals:
    /// `target` is the "ip:port" that answered (empty on failure).
    void finished(bool ok, const QString &target);

private:
    void runAdb(const QStringList &args, std::function<void(const QString &)> done);
    void tryTargets(QStringList targets);
    QStringList firstTargets() const;
    void finish(bool ok, const QString &target);

    QString adb;
    QString phone;
    bool active = false;
    bool mdnsTried = false;
    int preferredPort = 0;
};

#endif // ADB_WIFI_CONNECTOR_H
