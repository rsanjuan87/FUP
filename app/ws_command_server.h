#ifndef WS_COMMAND_SERVER_H
#define WS_COMMAND_SERVER_H

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QString>

class DevicesManager;
class QTimer;
class QWebSocket;
class QWebSocketServer;

/// WebSocket command channel of contract v2 (loopback, default port 44334, path /v2/ws).
///
/// Wire behavior (all frames are UTF-8 JSON text, at most 64 KiB):
///  - The phone connects (through `adb reverse`) without an Origin header; any upgrade that
///    carries one is refused with HTTP 403. Host must be localhost / 127.0.0.1 / [::1].
///  - The first message must be {"v":2,"type":"hello","deviceId","token","contract":2} within
///    5 s. Close codes: 4400 bad message/timeout/binary, 4401 bad token or rate limited,
///    4404 unknown device, 4409 replaced by a newer connection, 4413 message too large.
///    Success answers {"v":2,"type":"hello_ack","ok":true}.
///  - One live connection per device. Protocol pings every 20 s, closed after 2 missed pongs.
///  - Desktop to phone: notification_action, notification_open, dismiss, call_answer, call_reject, call_hangup,
///    each with an `id`; the phone answers {"type":"result","id","ok","error?","detail?"}.
///  - Phone to desktop: events call_state, and the request launch_on_display {package,
///    activity, displayId} (FUP Desktop shell; answered with a result).
class WsCommandServer : public QObject
{
    Q_OBJECT
public:
    explicit WsCommandServer(DevicesManager *manager, QObject *parent = nullptr);
    ~WsCommandServer() override;

    bool start(quint16 port);
    bool isListening() const;
    quint16 port() const;

    bool isConnected(const QString &deviceId) const;
    /// Sends a command. Returns its id, or an empty string when the device has no live
    /// connection. The result (or "timeout") reaches Device::handleCommandResult().
    QString sendCommand(const QString &deviceId, const QString &type, const QJsonObject &fields,
                        int timeoutMs);
    /// Closes the connection of a device that went away.
    void closeDevice(const QString &deviceId);
    /// Listens on every interface (phones paired over Wi-Fi) or only on localhost again.
    void setLan(bool enabled);

private slots:
    void onNewConnection();

private:
    quint16 listenPort = 0;
    bool lan = false;
    struct Conn {
        QString deviceId;
        bool authed = false;
        int missedPongs = 0;
        QTimer *helloTimer = nullptr;
        QTimer *pingTimer = nullptr;
    };
    struct Pending {
        QString deviceId;
        QWebSocket *socket = nullptr;
        QTimer *timer = nullptr;
    };

    void closeWith(QWebSocket *socket, int code, const QString &reason);
    void handleText(QWebSocket *socket, const QString &text);
    void handleHello(QWebSocket *socket, Conn &conn, const QJsonObject &message);
    void handleSocketClosed(QWebSocket *socket);
    void failPending(QWebSocket *socket, const QString &error);
    void finishPending(const QString &commandId, bool ok, const QString &error, const QString &detail);

    DevicesManager *manager;
    QWebSocketServer *server = nullptr;
    QHash<QWebSocket *, Conn> conns;
    QHash<QString, QWebSocket *> active;
    QHash<QString, Pending> pending;
    quint64 commandCounter = 0;
};

#endif // WS_COMMAND_SERVER_H
