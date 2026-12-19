#include "ws_command_server.h"

#include "Defs.h"
#include "Device.h"
#include "devicesmanager.h"

#include <QHostAddress>
#include <QJsonDocument>
#include <QNetworkRequest>
#include <QPointer>
#include <QTimer>
#include <QWebSocket>
#include <QWebSocketCorsAuthenticator>
#include <QWebSocketServer>

namespace {
constexpr int kHelloTimeoutMs = 5000;
constexpr int kPingIntervalMs = 20000;
constexpr int kMaxMissedPongs = 2;
constexpr int kMaxConnections = 32;
constexpr int kMaxMessageBytes = 64 * 1024;
/// Qt's own limit is higher than the contract's, so oversized messages get our 4413 code
/// instead of Qt's 1009 (only frames beyond this limit get 1009).
constexpr quint64 kQtMessageLimit = 256 * 1024;
const char kPath[] = "/v2/ws";

constexpr int kCloseBadMessage = 4400;
constexpr int kCloseUnauthorized = 4401;
constexpr int kCloseUnknownDevice = 4404;
constexpr int kCloseReplaced = 4409;
constexpr int kCloseTooLarge = 4413;

QString compactJson(const QJsonObject &object)
{
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}
} // namespace

WsCommandServer::WsCommandServer(DevicesManager *manager, QObject *parent)
    : QObject(parent), manager(manager)
{
    server = new QWebSocketServer(QStringLiteral("FUP"), QWebSocketServer::NonSecureMode, this);
    server->setMaxPendingConnections(16);
    // Browsers can open WebSockets to localhost and CORS does not apply: every upgrade that
    // names an origin is refused (the phone's OkHttp client sends none).
    connect(server, &QWebSocketServer::originAuthenticationRequired, this,
            [](QWebSocketCorsAuthenticator *authenticator) {
        if (!authenticator->origin().isEmpty())
            authenticator->setAllowed(false);
    });
    connect(server, &QWebSocketServer::newConnection, this, &WsCommandServer::onNewConnection);
}

WsCommandServer::~WsCommandServer()
{
    if (server != nullptr)
        server->close();
}

void WsCommandServer::setLan(bool enabled)
{
    lan = enabled;
    if (listenPort == 0 || !server->isListening())
        return;
    server->close();
    if (!server->listen(lan ? QHostAddress::Any : QHostAddress::LocalHost, listenPort))
        qWarning() << "Could not restart the WebSocket server:" << server->errorString();
}

bool WsCommandServer::start(quint16 port)
{
    listenPort = port;
    if (!server->listen(lan ? QHostAddress::Any : QHostAddress::LocalHost, port)) {
        qWarning() << "Could not start the WebSocket server:" << server->errorString();
        return false;
    }
    qDebug() << "WebSocket server listening on localhost port" << port;
    return true;
}

bool WsCommandServer::isListening() const
{
    return server->isListening();
}

quint16 WsCommandServer::port() const
{
    return server->serverPort();
}

bool WsCommandServer::isConnected(const QString &deviceId) const
{
    return active.contains(deviceId);
}

void WsCommandServer::closeWith(QWebSocket *socket, int code, const QString &reason)
{
    if (socket == nullptr)
        return;
    socket->close(static_cast<QWebSocketProtocol::CloseCode>(code), reason.left(100));
}

void WsCommandServer::onNewConnection()
{
    while (QWebSocket *socket = server->nextPendingConnection()) {
        socket->setParent(this);
        socket->setMaxAllowedIncomingMessageSize(kQtMessageLimit);
        socket->setMaxAllowedIncomingFrameSize(kQtMessageLimit);

        const QNetworkRequest request = socket->request();
        const bool hasOrigin = request.hasRawHeader("Origin") || !socket->origin().isEmpty();
        // A phone on the local network connects with the computer's IP as Host. Only allowed
        // while LAN mode is on; the token in the hello is still mandatory.
        const bool remotePeer = !socket->peerAddress().isLoopback();
        const bool localHost = remotePeer ? lan
                                          : Defs::isLocalHostHeader(QString::fromLatin1(request.rawHeader("Host")));
        const bool pathOk = socket->requestUrl().path() == QLatin1String(kPath);

        Conn conn;
        conns.insert(socket, conn);
        connect(socket, &QWebSocket::disconnected, this, [this, socket]() {
            handleSocketClosed(socket);
        });
        connect(socket, &QWebSocket::textMessageReceived, this, [this, socket](const QString &text) {
            handleText(socket, text);
        });
        connect(socket, &QWebSocket::binaryMessageReceived, this, [this, socket](const QByteArray &) {
            closeWith(socket, kCloseBadMessage, QStringLiteral("binary frames are not supported"));
        });
        connect(socket, &QWebSocket::pong, this, [this, socket](quint64, const QByteArray &) {
            auto it = conns.find(socket);
            if (it != conns.end())
                it->missedPongs = 0;
        });

        if (conns.size() > kMaxConnections || hasOrigin || !localHost || !pathOk) {
            closeWith(socket, kCloseBadMessage, QStringLiteral("rejected"));
            continue;
        }

        // The phone must say hello (with the token) within 5 seconds.
        QTimer *helloTimer = new QTimer(socket);
        helloTimer->setSingleShot(true);
        connect(helloTimer, &QTimer::timeout, this, [this, socket]() {
            auto it = conns.find(socket);
            if (it != conns.end() && !it->authed)
                closeWith(socket, kCloseBadMessage, QStringLiteral("hello timeout"));
        });
        helloTimer->start(kHelloTimeoutMs);
        conns[socket].helloTimer = helloTimer;
    }
}

void WsCommandServer::handleText(QWebSocket *socket, const QString &text)
{
    auto it = conns.find(socket);
    if (it == conns.end())
        return;
    if (text.toUtf8().size() > kMaxMessageBytes) {
        closeWith(socket, kCloseTooLarge, QStringLiteral("message too large"));
        return;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(text.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        closeWith(socket, kCloseBadMessage, QStringLiteral("bad json"));
        return;
    }
    const QJsonObject message = document.object();
    const QString type = message.value("type").toString();

    if (!it->authed) {
        if (type != QLatin1String("hello")) {
            closeWith(socket, kCloseBadMessage, QStringLiteral("hello expected"));
            return;
        }
        handleHello(socket, *it, message);
        return;
    }

    Device *device = manager != nullptr ? manager->get(it->deviceId) : nullptr;
    if (device == nullptr) {
        closeWith(socket, kCloseUnknownDevice, QStringLiteral("unknown device"));
        return;
    }

    if (type == QLatin1String("result")) {
        const QString commandId = message.value("id").toString();
        const auto pendingIt = pending.constFind(commandId);
        // A result is only accepted from the socket the command was sent on.
        if (pendingIt == pending.constEnd() || pendingIt->socket != socket)
            return;
        finishPending(commandId, message.value("ok").toBool(false),
                      message.value("error").toString().left(64),
                      message.value("detail").toString().left(256));
    } else if (type == QLatin1String("call_state")) {
        device->handleCallState(message);
    } else if (type == QLatin1String("install_state")) {
        emit device->installStateChanged(message.value("share").toString().left(40),
                                         message.value("state").toString().left(24),
                                         message.value("error").toString().left(160));
    } else if (type == QLatin1String("launch_on_display")) {
        // FUP Desktop (on the virtual display) asks the desktop to start an app there:
        // the phone-side app cannot start activities on a shell-created display itself.
        const QString error = device->launchOnDesktopDisplay(
            message.value("package").toString(), message.value("activity").toString(),
            message.value("displayId").toInt(-1));
        if (message.value("id").isString()) {
            QJsonObject reply;
            reply.insert("v", 2);
            reply.insert("type", "result");
            reply.insert("id", message.value("id").toString());
            reply.insert("ok", error.isEmpty());
            if (!error.isEmpty())
                reply.insert("error", error);
            socket->sendTextMessage(compactJson(reply));
        }
    } else if (type == QLatin1String("window_action")) {
        const QString error = device->windowAction(message.value("package").toString(),
                                                   message.value("action").toString(),
                                                   message.value("displayId").toInt(-1));
        if (message.value("id").isString()) {
            QJsonObject reply;
            reply.insert("v", 2);
            reply.insert("type", "result");
            reply.insert("id", message.value("id").toString());
            reply.insert("ok", error.isEmpty());
            if (!error.isEmpty())
                reply.insert("error", error);
            socket->sendTextMessage(compactJson(reply));
        }
    } else if (type == QLatin1String("hello")) {
        // A second hello is ignored.
    } else if (message.value("id").isString()) {
        QJsonObject reply;
        reply.insert("v", 2);
        reply.insert("type", "result");
        reply.insert("id", message.value("id").toString());
        reply.insert("ok", false);
        reply.insert("error", "unsupported");
        socket->sendTextMessage(compactJson(reply));
    }
    // Unknown types without an id are ignored.
}

void WsCommandServer::handleHello(QWebSocket *socket, Conn &conn, const QJsonObject &message)
{
    const QString deviceId = message.value("deviceId").toString();
    const QString token = message.value("token").toString();
    if (deviceId.isEmpty() || deviceId.size() > 256) {
        closeWith(socket, kCloseBadMessage, QStringLiteral("bad hello"));
        return;
    }
    Device *device = manager != nullptr ? manager->get(deviceId) : nullptr;
    if (device == nullptr) {
        closeWith(socket, kCloseUnknownDevice, QStringLiteral("unknown device"));
        return;
    }
    // The channel is new in v2, so there is no legacy window here: a valid token is required.
    if (device->checkToken(token) != Device::TokenCheck::Ok) {
        const bool blocked = device->authLimiter().recordFailure();
        if (blocked && device->authLimiter().takeWarning())
            device->warnTray(QStringLiteral("FUP"),
                             QStringLiteral("Too many failed pairing attempts on the command channel."));
        closeWith(socket, kCloseUnauthorized,
                  blocked ? QStringLiteral("rate limited") : QStringLiteral("unauthorized"));
        return;
    }
    device->markAuthenticated();
    if (!socket->peerAddress().isLoopback() && manager != nullptr)
        manager->markWifiLinked(device);

    // One live connection per device: the older one is replaced.
    QWebSocket *old = active.value(deviceId, nullptr);
    if (old != nullptr && old != socket)
        closeWith(old, kCloseReplaced, QStringLiteral("replaced"));

    conn.authed = true;
    conn.deviceId = deviceId;
    conn.missedPongs = 0;
    if (conn.helloTimer != nullptr)
        conn.helloTimer->stop();
    active.insert(deviceId, socket);

    QTimer *pingTimer = new QTimer(socket);
    connect(pingTimer, &QTimer::timeout, this, [this, socket]() {
        auto it = conns.find(socket);
        if (it == conns.end())
            return;
        if (it->missedPongs >= kMaxMissedPongs) {
            closeWith(socket, 1001, QStringLiteral("pong timeout"));
            return;
        }
        ++it->missedPongs;
        socket->ping();
    });
    pingTimer->start(kPingIntervalMs);
    conn.pingTimer = pingTimer;

    QJsonObject ack;
    ack.insert("v", 2);
    ack.insert("type", "hello_ack");
    ack.insert("ok", true);
    socket->sendTextMessage(compactJson(ack));
    device->setCommandChannelUp(true);
}

void WsCommandServer::handleSocketClosed(QWebSocket *socket)
{
    const auto it = conns.constFind(socket);
    const QString deviceId = it != conns.constEnd() ? it->deviceId : QString();
    const bool wasAuthed = it != conns.constEnd() && it->authed;
    conns.remove(socket);
    failPending(socket, QStringLiteral("closed"));

    if (wasAuthed && active.value(deviceId, nullptr) == socket) {
        active.remove(deviceId);
        Device *device = manager != nullptr ? manager->get(deviceId) : nullptr;
        if (device != nullptr)
            device->setCommandChannelUp(false);
    }
    socket->deleteLater();
}

QString WsCommandServer::sendCommand(const QString &deviceId, const QString &type,
                                     const QJsonObject &fields, int timeoutMs)
{
    QWebSocket *socket = active.value(deviceId, nullptr);
    if (socket == nullptr)
        return QString();

    const QString commandId = QStringLiteral("d-") + QString::number(++commandCounter);
    QJsonObject object = fields;
    object.insert("v", 2);
    object.insert("type", type);
    object.insert("id", commandId);
    const QString payload = compactJson(object);
    if (payload.toUtf8().size() > kMaxMessageBytes)
        return QString();

    QTimer *timer = new QTimer(this);
    timer->setSingleShot(true);
    connect(timer, &QTimer::timeout, this, [this, commandId]() {
        finishPending(commandId, false, QStringLiteral("timeout"),
                      QStringLiteral("no result from the phone"));
    });
    Pending entry;
    entry.deviceId = deviceId;
    entry.socket = socket;
    entry.timer = timer;
    pending.insert(commandId, entry);
    timer->start(timeoutMs);

    socket->sendTextMessage(payload);
    return commandId;
}

void WsCommandServer::finishPending(const QString &commandId, bool ok, const QString &error,
                                    const QString &detail)
{
    const auto it = pending.find(commandId);
    if (it == pending.end())
        return;
    const Pending entry = it.value();
    pending.erase(it);
    if (entry.timer != nullptr) {
        entry.timer->stop();
        entry.timer->deleteLater();
    }
    Device *device = manager != nullptr ? manager->get(entry.deviceId) : nullptr;
    if (device == nullptr)
        return;
    Device::CommandResult result;
    result.id = commandId;
    result.ok = ok;
    result.error = ok ? QString() : error;
    result.detail = detail;
    device->handleCommandResult(result);
}

void WsCommandServer::failPending(QWebSocket *socket, const QString &error)
{
    QStringList ids;
    for (auto it = pending.constBegin(); it != pending.constEnd(); ++it) {
        if (it->socket == socket)
            ids << it.key();
    }
    for (const QString &commandId : qAsConst(ids))
        finishPending(commandId, false, error, QStringLiteral("connection closed"));
}

void WsCommandServer::closeDevice(const QString &deviceId)
{
    QWebSocket *socket = active.value(deviceId, nullptr);
    if (socket != nullptr)
        closeWith(socket, 1001, QStringLiteral("device removed"));
}
