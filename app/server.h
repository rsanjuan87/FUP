#ifndef SERVER_H
#define SERVER_H

#include "Defs.h"
#include "devicesmanager.h"
#include <QByteArray>
#include <QHash>
#include <QMap>
#include <QObject>
#include <QTcpServer>
#include <QTcpSocket>

class QTimer;
class Device;

enum class HttpMethod {
    GET,
    POST,
    PUT,
    DELETE,
    PATCH,
    HEAD,
    OPTIONS,
    UNKNOWN


};


enum class EndPoints{
    notifStatus,
    launchers,
    launcher_icon,
    wallpaper,
    notification,
    hello,
    wifiPair,
    companionApk,
    unknown
};


class HttpServer : public QTcpServer
{
    Q_OBJECT

public:
    explicit HttpServer(QObject *parent = nullptr) : QTcpServer(parent) {}
    HttpMethod parseMethod(const QString &methodString);
    EndPoints parseEndPoint(const QString &pathString);

    void setManager(DevicesManager *manager);
    /// Listens on every interface (phones on the local network) or only on localhost.
    void setLan(bool enabled);
public slots:
    /// Starts listening on localhost. Returns false when the port is not available.
    bool start();

protected:
    void incomingConnection(qintptr socketDescriptor) override;

private slots:
    void readClient();
    void handleGet(QTcpSocket *socket, const QString &path, const QMap<QString, QString> &headers);
    void handlePost(QTcpSocket *socket, const QString &path, const QMap<QString, QString> &headers, const QString body);
    void sendResponse(QTcpSocket *socket, const QString &status, const QString &body);

private:
    struct ClientState {
        QByteArray buffer;
        QTimer *timeoutTimer = nullptr;
        bool responded = false;
    };

    void cleanupClient(QTcpSocket *socket);
    /// Checks the pairing token of an Android-to-desktop request (contract v2). Returns true
    /// when the request may go on. Otherwise the response (401 or 429) was already sent.
    /// `authenticated` tells whether a valid token was presented.
    bool authorize(QTcpSocket *socket, Device *dev, const QMap<QString, QString> &headers,
                   bool *authenticated, bool remotePeer);
    void handleWifiPair(QTcpSocket *socket, const QString &body);
    void sendBinary(QTcpSocket *socket, const QByteArray &data, const QByteArray &contentType,
                    const QByteArray &additionalHeaders);
    void sendJson(QTcpSocket *socket, const QString &status, const QByteArray &json,
                  const QByteArray &additionalHeaders = QByteArray());
    void sendResponseWithHeaders(QTcpSocket *socket,
                                 const QString &status,
                                 const QString &body,
                                 const QByteArray &additionalHeaders,
                                 const QByteArray &contentType = "text/plain");

    QHash<QTcpSocket*, ClientState> clientStates;
    DevicesManager *devManager = nullptr;
    bool lan = false;
};



#endif // SERVER_H
