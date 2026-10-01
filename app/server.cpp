#include "server.h"

#include "devicesmanager.h"

#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QTimer>

namespace {
constexpr qint64 kMaxHeaderBytes = 64 * 1024;
constexpr qint64 kMaxBodyBytes = 16 * 1024 * 1024;
constexpr int kRequestTimeoutMs = 10000;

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

bool isSafePathComponent(const QString &value)
{
    return !value.isEmpty()
            && value != "."
            && value != ".."
            && !value.contains('/')
            && !value.contains('\\');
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

void HttpServer::start()
{
    if (!listen(QHostAddress::LocalHost, Defs::serverPort)) {
        qDebug() << "Could not start the server";
        throw "Could not start the server";
    }

    qDebug() << "Server listening on localhost port " << Defs::serverPort;
}

void HttpServer::incomingConnection(qintptr socketDescriptor)
{
    QTcpSocket *socket = new QTcpSocket(this);
    if (!socket->setSocketDescriptor(socketDescriptor)) {
        socket->deleteLater();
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
        if (contentLength > kMaxBodyBytes) {
            sendResponse(socket, "413 Payload Too Large", "Request body is too large");
            return;
        }
    }

    const HttpMethod httpMethod = parseMethod(QString::fromLatin1(requestParts.at(0)));
    const QString path = QString::fromUtf8(requestParts.at(1));
    if (path.isEmpty() || !path.startsWith('/')) {
        sendResponse(socket, "400 Bad Request", "Invalid request target");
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

    switch (endpoint) {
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
        if (!isSafePathComponent(pkgId)) {
            sendResponse(socket, "400 Bad Request", "Invalid package id");
            return;
        }

        bool originalSizeOk = false;
        const qint64 originalSize = headers.value("originalsize").toLongLong(&originalSizeOk);
        if (!originalSizeOk || originalSize <= 0 || originalSize > kMaxBodyBytes) {
            sendResponse(socket, "400 Bad Request", "Invalid originalSize");
            return;
        }

        // A cached icon needs no upload, but this check happens after the body is complete.
        if (dev->checkIcon(pkgId, static_cast<int>(originalSize))) {
            sendResponse(socket, "204 No Content", "");
            return;
        }

        QByteArray decoded;
        if (!decodeBase64(body, decoded) || decoded.size() != originalSize) {
            sendResponse(socket, "400 Bad Request", "Malformed icon body");
            return;
        }

        dev->saveIcon(pkgId, decoded);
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
    case EndPoints::unknown:
        sendResponse(socket, "404 Not Found", "Unknown route");
        return;
    }
}

void HttpServer::sendResponse(QTcpSocket *socket, const QString &status, const QString &body)
{
    sendResponseWithHeaders(socket, status, body, QByteArray());
}

void HttpServer::sendResponseWithHeaders(QTcpSocket *socket,
                                         const QString &status,
                                         const QString &body,
                                         const QByteArray &additionalHeaders)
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
    response += "Content-Type: text/plain\r\n";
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
    if (pathString == "/notification")
        return EndPoints::notification;
    return EndPoints::unknown;
}
