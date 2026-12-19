#ifndef PACKAGE_SHARE_H
#define PACKAGE_SHARE_H

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QString>
#include <functional>

class QTcpSocket;

/// Files offered to a phone linked over Wi-Fi so that it can install them (no adb): each file gets a random
/// 128-bit id and is served once at `GET /v2/package/<id>` by HttpServer, for a limited time.
class PackageShare : public QObject
{
    Q_OBJECT
public:
    struct Info {
        QString id;
        qint64 size = 0;
        QString sha256;
    };

    static PackageShare &instance();

    /// Hashes the file in the background and offers it; `ready(ok, info)` runs on the GUI thread.
    void share(const QString &file, std::function<void(bool, const Info &)> ready);
    void unshare(const QString &id);
    bool isShared(const QString &id) const;
    /// Streams the file to the socket (headers + body) and closes it at the end. False when the id is unknown.
    bool serve(QTcpSocket *socket, const QString &id);

    static bool isValidId(const QString &id);

signals:
    /// Bytes handed to the network so far.
    void progress(const QString &id, qint64 sent, qint64 total);

private:
    struct Entry {
        QString path;
        qint64 size = 0;
        QDateTime expires;
    };
    QHash<QString, Entry> entries;
};

#endif // PACKAGE_SHARE_H
