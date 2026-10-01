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
    notification,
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
public slots:
    void start();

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
    void sendResponseWithHeaders(QTcpSocket *socket,
                                 const QString &status,
                                 const QString &body,
                                 const QByteArray &additionalHeaders);

    QHash<QTcpSocket*, ClientState> clientStates;
    DevicesManager *devManager = nullptr;
};



#endif // SERVER_H
