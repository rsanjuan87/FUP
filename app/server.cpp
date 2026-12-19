#include "server.h"
#include "package_share.h"

#include "devicesmanager.h"

#include "companion_apk.h"
#include "pairing_auth.h"
#include "wifi_pairing.h"
#include <QHostInfo>

#include <QFile>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QTimer>

namespace {
constexpr qint64 kMaxHeaderBytes = 64 * 1024;
/// Largest body of any endpoint (the icon upload); see maxBodyFor().
constexpr qint64 kMaxBodyBytes = 1024 * 1024;
constexpr qint64 kMaxIconBodyBytes = 1024 * 1024;
constexpr qint64 kMaxListBodyBytes = 512 * 1024;
constexpr qint64 kMaxSmallBodyBytes = 16 * 1024;
constexpr int kRequestTimeoutMs = 10000;
constexpr int kMaxConnections = 16;

/// Per-endpoint body limit, so a small request cannot make the server buffer a megabyte.
qint64 maxBodyFor(const QString &path)
{
    if (path == QLatin1String("/launcher-icon") || path == QLatin1String("/wallpaper"))
        return kMaxIconBodyBytes;
    if (path == QLatin1String("/notification") || path == QLatin1String("/launchers"))
        return kMaxListBodyBytes;
    return kMaxSmallBodyBytes;
}

bool isValidHeaderName(const QByteArray &name)
{
    if (name.isEmpty()) {
        return false;
    }

    for (const char character : name) {
        const bool isAlphaNumeric = (character >= 'A' && character <= 'Z')
                || (character >= 'a' && character <= 'z')
                || (character >= '0' && character <= '9');
        const bool isTokenCharacter = isAlphaNumeric
                || character == '!' || character == '#'
                || character == '$' || character == '%'
                || character == '&' || character == '\''
                || character == '*' || character == '+'
                || character == '-' || character == '.'
                || character == '^' || character == '_'
                || character == '`' || character == '|'
                || character == '~';
        if (!isTokenCharacter) {
            return false;
        }
    }

    return true;
}

bool decodeBase64(const QString &value, QByteArray &decoded)
{
    const QByteArray encoded = value.toLatin1();
    if (encoded.isEmpty() || encoded.size() % 4 != 0) {
        return false;
    }

    const int firstPadding = encoded.indexOf('=');
    if (firstPadding >= 0) {
        if (encoded.size() - firstPadding > 2) {
            return false;
        }
        for (int index = firstPadding; index < encoded.size(); ++index) {
            if (encoded.at(index) != '=') {
                return false;
            }
        }
    }

    const int dataLength = firstPadding >= 0 ? firstPadding : encoded.size();
    for (int index = 0; index < dataLength; ++index) {
        const char character = encoded.at(index);
        const bool validCharacter = (character >= 'A' && character <= 'Z')
                || (character >= 'a' && character <= 'z')
                || (character >= '0' && character <= '9')
                || character == '+'
                || character == '/';
        if (!validCharacter) {
            return false;
        }
    }

    decoded = QByteArray::fromBase64(encoded);
    return !decoded.isEmpty();
}

bool parseJson(const QString &body, QJsonDocument &document)
{
    QJsonParseError error;
    document = QJsonDocument::fromJson(body.toUtf8(), &error);
    return error.error == QJsonParseError::NoError && !document.isNull();
}
}

HttpMethod HttpServer::parseMethod(const QString &methodString)
{
    if (methodString == "GET") return HttpMethod::GET;
    if (methodString == "POST") return HttpMethod::POST;
    if (methodString == "PUT") return HttpMethod::PUT;
    if (methodString == "DELETE") return HttpMethod::DELETE;
    if (methodString == "PATCH") return HttpMethod::PATCH;
    if (methodString == "HEAD") return HttpMethod::HEAD;
    if (methodString == "OPTIONS") return HttpMethod::OPTIONS;
    return HttpMethod::UNKNOWN;
}

void HttpServer::setManager(DevicesManager *manager)
{
    devManager = manager;
}

void HttpServer::setLan(bool enabled)
{
    lan = enabled;
    if (!isListening())
        return;
    close();
    if (!listen(lan ? QHostAddress::Any : QHostAddress::LocalHost, Defs::serverPort))
        qWarning() << "Could not restart the server:" << errorString();
}

bool HttpServer::start()
{
    lan = devManager != nullptr && devManager->lanEnabled();
    if (!listen(lan ? QHostAddress::Any : QHostAddress::LocalHost, Defs::serverPort)) {
        qWarning() << "Could not start the server:" << errorString();
        return false;
    }

    qDebug() << "Server listening on localhost port " << Defs::serverPort;
    return true;
}

void HttpServer::incomingConnection(qintptr socketDescriptor)
{
    QTcpSocket *socket = new QTcpSocket(this);
    if (!socket->setSocketDescriptor(socketDescriptor)) {
        socket->deleteLater();
        return;
    }

    // Anything that is not on this computer needs LAN mode.
    if (!socket->peerAddress().isLoopback() && !lan) {
        socket->abort();
        socket->deleteLater();
        return;
    }

    // Bounded number of simultaneous connections: the extra ones get a quick 503.
    if (clientStates.size() >= kMaxConnections) {
        socket->write("HTTP/1.1 503 Service Unavailable\r\nX-FUP-Contract: 2\r\n"
                      "Retry-After: 1\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
        socket->disconnectFromHost();
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        QTimer::singleShot(2000, socket, [socket]() { socket->abort(); });
        return;
    }

    socket->setReadBufferSize(kMaxHeaderBytes + kMaxBodyBytes + 1);

    ClientState state;
    state.timeoutTimer = new QTimer(this);
    state.timeoutTimer->setSingleShot(true);
    clientStates.insert(socket, state);

    connect(socket, &QTcpSocket::readyRead, this, &HttpServer::readClient);
    connect(socket, &QTcpSocket::disconnected, this, [this, socket]() {
        cleanupClient(socket);
        socket->deleteLater();
    });
    connect(state.timeoutTimer, &QTimer::timeout, this, [this, socket]() {
        if (clientStates.contains(socket)) {
            sendResponse(socket, "408 Request Timeout", "Request timed out");
        }
    });
    state.timeoutTimer->start(kRequestTimeoutMs);
}

void HttpServer::readClient()
{
    QTcpSocket *socket = qobject_cast<QTcpSocket*>(sender());
    if (socket == nullptr) {
        return;
    }

    auto stateIt = clientStates.find(socket);
    if (stateIt == clientStates.end() || stateIt->responded) {
        return;
    }

    const QByteArray newData = socket->read(kMaxHeaderBytes + kMaxBodyBytes + 1);
    if (!newData.isEmpty()) {
        stateIt->buffer.append(newData);
    }

    QByteArray &buffer = stateIt->buffer;
    if (buffer.size() > kMaxHeaderBytes + kMaxBodyBytes) {
        sendResponse(socket, "413 Payload Too Large", "Request is too large");
        return;
    }

    const int headerEnd = buffer.indexOf("\r\n\r\n");
    if (headerEnd == -1) {
        if (buffer.size() > kMaxHeaderBytes) {
            sendResponse(socket, "431 Request Header Fields Too Large", "Request headers are too large");
        }
        return;
    }

    if (headerEnd > kMaxHeaderBytes) {
        sendResponse(socket, "431 Request Header Fields Too Large", "Request headers are too large");
        return;
    }

    const QByteArray header = buffer.left(headerEnd);
    QList<QByteArray> requestLines = header.split('\n');
    for (int lineIndex = 0; lineIndex < requestLines.size(); ++lineIndex) {
        QByteArray &line = requestLines[lineIndex];
        const bool isLast = lineIndex == requestLines.size() - 1;
        if (!isLast) {
            if (!line.endsWith('\r')) {
                sendResponse(socket, "400 Bad Request", "Invalid line ending");
                return;
            }
            line.chop(1);
        }
        if (line.contains('\r')) {
            sendResponse(socket, "400 Bad Request", "Invalid line ending");
            return;
        }
    }

    if (requestLines.isEmpty() || requestLines.first().isEmpty()) {
        sendResponse(socket, "400 Bad Request", "Invalid request");
        return;
    }

    const QList<QByteArray> requestParts = requestLines.first().split(' ');
    if (requestParts.size() != 3
            || requestParts.at(0).isEmpty()
            || requestParts.at(1).isEmpty()
            || requestParts.at(2).isEmpty()) {
        sendResponse(socket, "400 Bad Request", "Invalid request format");
        return;
    }

    if (requestParts.at(2) != "HTTP/1.0" && requestParts.at(2) != "HTTP/1.1") {
        sendResponse(socket, "505 HTTP Version Not Supported", "Unsupported HTTP version");
        return;
    }

    QMap<QString, QString> headers;
    for (int index = 1; index < requestLines.size(); ++index) {
        const QByteArray &line = requestLines.at(index);
        const int separator = line.indexOf(':');
        if (separator <= 0) {
            sendResponse(socket, "400 Bad Request", "Invalid header");
            return;
        }

        const QByteArray name = line.left(separator);
        if (!isValidHeaderName(name)) {
            sendResponse(socket, "400 Bad Request", "Invalid header name");
            return;
        }

        const QString key = QString::fromLatin1(name).toLower();
        if (headers.contains(key)) {
            sendResponse(socket, "400 Bad Request", "Duplicate header");
            return;
        }
        headers.insert(key, QString::fromUtf8(line.mid(separator + 1)).trimmed());
    }

    // A phone on the local network reaches the computer by IP: only loopback peers are held to
    // the localhost Host header (the token still protects every endpoint but /wifi/pair).
    if (socket->peerAddress().isLoopback() && !Defs::isLocalHostHeader(headers.value("host"))) {
        sendResponse(socket, "400 Bad Request", "Invalid Host header");
        return;
    }

    // A browser page can reach localhost: any request that names an origin is refused, also
    // preflights. The phone's client never sends one.
    if (headers.contains("origin")) {
        sendResponse(socket, "403 Forbidden", "Cross-origin requests are not allowed");
        return;
    }

    if (!headers.value("transfer-encoding").isEmpty()) {
        sendResponse(socket, "501 Not Implemented", "Transfer-Encoding is not supported");
        return;
    }

    if (!headers.value("expect").isEmpty()) {
        sendResponse(socket, "417 Expectation Failed", "Expectations are not supported");
        return;
    }

    qint64 contentLength = 0;
    if (headers.contains("content-length")) {
        bool ok = false;
        contentLength = headers.value("content-length").toLongLong(&ok);
        if (!ok || contentLength < 0) {
            sendResponse(socket, "400 Bad Request", "Invalid Content-Length");
            return;
        }
    }

    const HttpMethod httpMethod = parseMethod(QString::fromLatin1(requestParts.at(0)));
    const QString path = QString::fromUtf8(requestParts.at(1));
    if (path.isEmpty() || !path.startsWith('/')) {
        sendResponse(socket, "400 Bad Request", "Invalid request target");
        return;
    }
    if (contentLength > maxBodyFor(path)) {
        sendResponse(socket, "413 Payload Too Large", "Request body is too large");
        return;
    }

    switch (httpMethod) {
    case HttpMethod::GET:
        handleGet(socket, path, headers);
        return;
    case HttpMethod::OPTIONS:
        sendResponse(socket, "204 No Content", "");
        return;
    case HttpMethod::POST:
        break;
    default:
        sendResponseWithHeaders(socket,
                                "405 Method Not Allowed",
                                "Unsupported request method",
                                "Allow: GET, POST, OPTIONS\r\n");
        return;
    }

    const qint64 bodyOffset = headerEnd + 4;
    const qint64 bodyAvailable = buffer.size() - bodyOffset;
    if (bodyAvailable < contentLength) {
        return;
    }

    if (bodyAvailable > contentLength) {
        sendResponse(socket, "400 Bad Request", "Unexpected data after request body");
        return;
    }

    handlePost(socket, path, headers,
               QString::fromUtf8(buffer.mid(static_cast<int>(bodyOffset),
                                             static_cast<int>(contentLength))));
}

void HttpServer::handleGet(QTcpSocket *socket, const QString &path, const QMap<QString, QString> &headers)
{
    Q_UNUSED(headers)

    // A file shared with a Wi-Fi phone so that it can install it (see PackageShare).
    if (path.startsWith(QLatin1String("/v2/package/"))) {
        const QString id = path.mid(QStringLiteral("/v2/package/").size());
        auto stateIt = clientStates.find(socket);
        if (stateIt == clientStates.end() || !PackageShare::isValidId(id) || !PackageShare::instance().isShared(id)) {
            sendResponse(socket, "404 Not Found", "The requested resource was not found.");
            return;
        }
        // From here the connection is a long transfer: no request timeout.
        stateIt->responded = true;
        if (stateIt->timeoutTimer != nullptr)
            stateIt->timeoutTimer->stop();
        if (!PackageShare::instance().serve(socket, id))
            socket->disconnectFromHost();
        return;
    }
    if (path == "/") {
        sendResponse(socket, "200 OK", "Welcome to Qt HTTP Server!");
    } else if (path == "/about") {
        sendResponse(socket, "200 OK", "This is a simple Qt-based HTTP server.");
    } else {
        sendResponse(socket, "404 Not Found", "The requested resource was not found.");
    }
}

void HttpServer::handlePost(QTcpSocket *socket, const QString &path, const QMap<QString, QString> &headers, const QString body)
{
    const EndPoints endpoint = parseEndPoint(path);
    if (endpoint == EndPoints::unknown) {
        sendResponse(socket, "404 Not Found", "Unknown route");
        return;
    }
    if (endpoint == EndPoints::wifiPair) {
        handleWifiPair(socket, body);
        return;
    }
    const bool remotePeer = !socket->peerAddress().isLoopback();

    const QString deviceId = headers.value("deviceid");
    if (deviceId.isEmpty()) {
        sendResponse(socket, "400 Bad Request", "Missing deviceId");
        return;
    }

    if (devManager == nullptr) {
        sendResponse(socket, "503 Service Unavailable", "Device manager is unavailable");
        return;
    }

    Device *dev = devManager->get(deviceId);
    if (dev == nullptr) {
        qDebug() << "no device" << deviceId;
        sendResponse(socket, "404 Not Found", "Unknown device");
        return;
    }

    bool authenticated = false;
    if (!authorize(socket, dev, headers, &authenticated, remotePeer))
        return;
    dev->touchContact();
    if (remotePeer && authenticated) {
        bool isV4 = false;
        const quint32 v4 = socket->peerAddress().toIPv4Address(&isV4);
        if (isV4)
            dev->setPeerAddress(QHostAddress(v4).toString());
    }

    switch (endpoint) {
    case EndPoints::hello: {
        QJsonDocument document;
        if (!parseJson(body, document) || !document.isObject()) {
            sendResponse(socket, "400 Bad Request", "Malformed hello JSON");
            return;
        }
        const QJsonObject hello = document.object();
        // A Wi-Fi-only entry of this same phone (paired before it was connected with adb) is merged.
        if (authenticated && !Defs::isValidRemoteId(dev->id()))
            devManager->mergeRemote(hello.value("wifiId").toString().left(40), dev);
        dev->setPhoneHello(hello.value("contract").toInt(2),
                           hello.value("appVersion").toString().left(64),
                           hello.value("sdk").toInt(0),
                           hello.value("capabilities").toObject());
        QJsonObject reply;
        reply.insert("contract", 2);
        reply.insert("paired", authenticated);
        // Without a listening WebSocket server the field is left out: the phone stays
        // in "no command channel" mode.
        if (devManager->wsPort() != 0)
            reply.insert("wsPort", static_cast<int>(devManager->wsPort()));
        // A paired phone with an older companion is offered the cached APK; over Wi-Fi it
        // downloads it with POST /companion/apk and opens Android's installer.
        if (authenticated) {
            const QJsonObject offer = CompanionApk::updateOffer(
                hello.value("versionCode").toInt(0), hello.value("sdk").toInt(0));
            if (!offer.isEmpty())
                reply.insert("update", offer);
        }
        sendJson(socket, "200 OK", QJsonDocument(reply).toJson(QJsonDocument::Compact));
        return;
    }
    case EndPoints::companionApk: {
        const CompanionApk::Info &package = CompanionApk::current();
        QFile file(package.path);
        if (!authenticated || !package.valid || !file.open(QIODevice::ReadOnly)) {
            sendResponse(socket, "404 Not Found", "No update available");
            return;
        }
        qInfo() << "serving the companion APK to" << deviceId;
        sendBinary(socket, file.readAll(), "application/vnd.android.package-archive",
                   "X-FUP-Sha256: " + package.sha256.toLatin1() + "\r\n");
        return;
    }
    case EndPoints::launchers: {
        qDebug() << "received launchers" << deviceId;
        QJsonDocument document;
        if (!parseJson(body, document) || !document.isArray()) {
            sendResponse(socket, "400 Bad Request", "Malformed launchers JSON");
            return;
        }

        dev->setAllowedNotif(headers.value("notifstatus") == "true");
        dev->processLaunchers(body);
        sendResponse(socket, "200 OK", "received");
        return;
    }
    case EndPoints::launcher_icon: {
        qDebug() << "received launcher icon" << deviceId;
        const QString pkgId = headers.value("pkgid");
        if (!Defs::isSafePathComponent(pkgId)) {
            sendResponse(socket, "400 Bad Request", "Invalid package id");
            return;
        }

        bool originalSizeOk = false;
        const qint64 originalSize = headers.value("originalsize").toLongLong(&originalSizeOk);
        if (!originalSizeOk || originalSize <= 0 || originalSize > kMaxIconBodyBytes) {
            sendResponse(socket, "400 Bad Request", "Invalid originalSize");
            return;
        }

        QByteArray decoded;
        if (!decodeBase64(body, decoded) || decoded.size() != originalSize) {
            sendResponse(socket, "400 Bad Request", "Malformed icon body");
            return;
        }

        // The cache check compares the bytes, so it runs after the body is complete. An icon
        // whose content changed but kept its size is stored again.
        if (dev->checkIcon(pkgId, decoded)) {
            sendResponse(socket, "204 No Content", "");
            return;
        }

        if (!dev->saveIcon(pkgId, decoded)) {
            sendResponse(socket, "500 Internal Server Error", "Could not store icon");
            return;
        }
        sendResponse(socket, "200 OK", "received");
        return;
    }
    case EndPoints::wallpaper: {
        qDebug() << "received wallpaper" << deviceId;
        QByteArray decoded;
        if (!decodeBase64(body, decoded) || decoded.size() > kMaxIconBodyBytes) {
            sendResponse(socket, "400 Bad Request", "Malformed wallpaper body");
            return;
        }
        bool changed = false;
        if (!dev->saveWallpaper(decoded, &changed)) {
            sendResponse(socket, "400 Bad Request", "Invalid wallpaper image");
            return;
        }
        if (!changed) {
            sendResponse(socket, "204 No Content", "");
            return;
        }
        sendResponse(socket, "200 OK", "received");
        return;
    }
    case EndPoints::notification: {
        qDebug() << "received notifications" << deviceId;
        QJsonDocument document;
        if (!parseJson(body, document) || !document.isArray()) {
            sendResponse(socket, "400 Bad Request", "Malformed notification JSON");
            return;
        }

        dev->parseNotif(body, deviceId);
        sendResponse(socket, "200 OK", "received");
        return;
    }
    case EndPoints::notifStatus: {
        qDebug() << "received notification status" << deviceId;
        QJsonDocument document;
        if (!parseJson(body, document)
                || !document.isObject()
                || !document.object().contains("notifStatus")
                || (!document.object().value("notifStatus").isString()
                    && !document.object().value("notifStatus").isBool())) {
            sendResponse(socket, "400 Bad Request", "Malformed notification status JSON");
            return;
        }

        dev->parseStatus(body);
        sendResponse(socket, "200 OK", "received");
        return;
    }
    case EndPoints::wifiPair:
    case EndPoints::unknown:
        sendResponse(socket, "404 Not Found", "Unknown route");
        return;
    }
}

void HttpServer::handleWifiPair(QTcpSocket *socket, const QString &body)
{
    WifiPairing *pairing = devManager != nullptr ? devManager->wifiPairing() : nullptr;
    if (pairing == nullptr || !pairing->enabled() || !pairing->windowOpen()) {
        sendJson(socket, "403 Forbidden", "{\"error\":\"no_pairing_window\"}");
        return;
    }
    QJsonDocument document;
    if (!parseJson(body, document) || !document.isObject()) {
        sendResponse(socket, "400 Bad Request", "Malformed pairing JSON");
        return;
    }
    const QJsonObject request = document.object();
    if (!pairing->consume(request.value("code").toString().left(16))) {
        sendJson(socket, "401 Unauthorized", "{\"error\":\"bad_code\"}");
        return;
    }
    QString pairedId;
    const QString token = devManager->pairRemote(request.value("deviceId").toString(),
                                                 request.value("name").toString(),
                                                 request.value("maker").toString(),
                                                 request.value("knownId").toString().left(80), &pairedId);
    if (token.isEmpty()) {
        sendResponse(socket, "400 Bad Request", "Invalid device id");
        return;
    }
    QJsonObject reply;
    reply.insert("contract", 2);
    reply.insert("token", token);
    // The id the phone uses from now on: its own adb id when it is already a device here.
    reply.insert("deviceId", pairedId);
    reply.insert("wsPort", static_cast<int>(devManager->wsPort()));
    reply.insert("name", WifiPairing::hostName().left(64));
    sendJson(socket, "200 OK", QJsonDocument(reply).toJson(QJsonDocument::Compact));
}

bool HttpServer::authorize(QTcpSocket *socket, Device *dev, const QMap<QString, QString> &headers,
                           bool *authenticated, bool remotePeer)
{
    *authenticated = false;
    const bool hasTokenHeader = headers.contains("x-fup-token");
    const QString presented = headers.value("x-fup-token");
    const bool v2Peer = headers.value("x-fup-contract").toInt() >= 2 || hasTokenHeader;
    const Device::TokenCheck check = dev->checkToken(presented);

    if (check == Device::TokenCheck::Ok) {
        // A valid token is accepted even while failures are being counted, so noise from
        // another app cannot lock the real phone out.
        dev->markAuthenticated();
        *authenticated = true;
        if (remotePeer && devManager != nullptr)
            devManager->markWifiLinked(dev);
        return true;
    }

    // The warn-mode grace period is for old adb phones only: the network always needs a token.
    if (!remotePeer && dev->legacyWindowOpen()) {
        // authMode=warn and a device that never authenticated: log and accept.
        if (dev->shouldLogLegacyRequest())
            qWarning() << "device" << dev->id() << "sent a request without a valid token"
                       << "(accepted, authMode=warn)";
        // A v2 phone that has no (or a stale) token gets it again; v1 phones are left alone.
        if (v2Peer)
            dev->sendPair(false);
        else
            dev->noteLegacyRequest();
        return true;
    }

    const bool blocked = dev->authLimiter().recordFailure();
    if (blocked) {
        if (dev->authLimiter().takeWarning())
            dev->warnTray(QStringLiteral("FUP"),
                          QStringLiteral("Too many requests with a wrong pairing token from the phone."));
        sendJson(socket, "429 Too Many Requests", "{\"error\":\"too_many_requests\"}",
                 "Retry-After: 60\r\n");
        return false;
    }
    if (!remotePeer)
        dev->sendPair(false);
    const char *reason = check == Device::TokenCheck::Missing ? "missing_token" : "bad_token";
    sendJson(socket, "401 Unauthorized",
             QByteArray("{\"error\":\"unauthorized\",\"reason\":\"") + reason + "\"}");
    return false;
}

void HttpServer::sendJson(QTcpSocket *socket, const QString &status, const QByteArray &json,
                          const QByteArray &additionalHeaders)
{
    sendResponseWithHeaders(socket, status, QString::fromUtf8(json), additionalHeaders,
                            "application/json");
}

void HttpServer::sendBinary(QTcpSocket *socket, const QByteArray &data, const QByteArray &contentType,
                            const QByteArray &additionalHeaders)
{
    auto stateIt = clientStates.find(socket);
    if (stateIt == clientStates.end() || stateIt->responded)
        return;
    stateIt->responded = true;
    if (stateIt->timeoutTimer != nullptr)
        stateIt->timeoutTimer->stop();

    QByteArray response = "HTTP/1.1 200 OK\r\nContent-Type: " + contentType + "\r\n";
    response += "X-FUP-Contract: 2\r\n" + additionalHeaders;
    response += "Content-Length: " + QByteArray::number(data.size()) + "\r\n";
    response += "Connection: close\r\n\r\n";
    socket->write(response);
    socket->write(data);
    socket->disconnectFromHost();
    // A large body over Wi-Fi needs far longer than an error message to drain.
    QTimer::singleShot(120000, socket, [socket]() {
        if (socket->state() != QAbstractSocket::UnconnectedState)
            socket->abort();
    });
}

void HttpServer::sendResponse(QTcpSocket *socket, const QString &status, const QString &body)
{
    sendResponseWithHeaders(socket, status, body, QByteArray());
}

void HttpServer::sendResponseWithHeaders(QTcpSocket *socket,
                                         const QString &status,
                                         const QString &body,
                                         const QByteArray &additionalHeaders,
                                         const QByteArray &contentType)
{
    auto stateIt = clientStates.find(socket);
    if (stateIt == clientStates.end() || stateIt->responded) {
        return;
    }
    stateIt->responded = true;
    if (stateIt->timeoutTimer != nullptr) {
        stateIt->timeoutTimer->stop();
    }

    const QByteArray bodyBytes = body.toUtf8();
    const bool noContent = status.startsWith("204 ");
    QByteArray response = "HTTP/1.1 " + status.toUtf8() + "\r\n";
    response += "Content-Type: " + contentType + "\r\n";
    response += "X-FUP-Contract: 2\r\n";
    if (!additionalHeaders.isEmpty()) {
        response += additionalHeaders;
    }
    if (!noContent) {
        response += "Content-Length: " + QByteArray::number(bodyBytes.size()) + "\r\n";
    }
    response += "Connection: close\r\n";
    response += "\r\n";
    if (!noContent) {
        response += bodyBytes;
    }

    socket->write(response);
    socket->disconnectFromHost();
    QTimer::singleShot(5000, socket, [socket]() {
        if (socket->state() != QAbstractSocket::UnconnectedState) {
            socket->abort();
        }
    });
}

void HttpServer::cleanupClient(QTcpSocket *socket)
{
    auto stateIt = clientStates.find(socket);
    if (stateIt == clientStates.end()) {
        return;
    }

    if (stateIt->timeoutTimer != nullptr) {
        stateIt->timeoutTimer->stop();
        stateIt->timeoutTimer->deleteLater();
    }
    clientStates.erase(stateIt);
}

EndPoints HttpServer::parseEndPoint(const QString &pathString)
{
    if (pathString == "/notifStatus")
        return EndPoints::notifStatus;
    if (pathString == "/launchers")
        return EndPoints::launchers;
    if (pathString == "/launcher-icon")
        return EndPoints::launcher_icon;
    if (pathString == "/wallpaper")
        return EndPoints::wallpaper;
    if (pathString == "/notification")
        return EndPoints::notification;
    if (pathString == "/hello")
        return EndPoints::hello;
    if (pathString == "/companion/apk")
        return EndPoints::companionApk;
    if (pathString == "/wifi/pair")
        return EndPoints::wifiPair;
    return EndPoints::unknown;
}
