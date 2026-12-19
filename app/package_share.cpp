#include "package_share.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QPointer>
#include <thread>

namespace {
constexpr int kLifetimeMinutes = 60;
constexpr qint64 kChunk = 256 * 1024;
constexpr qint64 kBuffered = 2 * 1024 * 1024;
}

PackageShare &PackageShare::instance()
{
    static PackageShare share;
    return share;
}

bool PackageShare::isValidId(const QString &id)
{
    static const QRegularExpression pattern(QRegularExpression::anchoredPattern(QStringLiteral("[0-9a-f]{32}")));
    return pattern.match(id).hasMatch();
}

void PackageShare::share(const QString &file, std::function<void(bool, const Info &)> ready)
{
    const QFileInfo info(file);
    if (!info.isFile() || info.size() <= 0) {
        ready(false, Info());
        return;
    }
    // Hashing a big file takes a while: a worker thread, the answer comes back on the GUI thread.
    QPointer<PackageShare> self(this);
    std::thread([self, file, info, ready]() {
        QString sha;
        QFile f(file);
        if (f.open(QIODevice::ReadOnly)) {
            QCryptographicHash hash(QCryptographicHash::Sha256);
            if (hash.addData(&f))
                sha = QString::fromLatin1(hash.result().toHex());
        }
        if (self.isNull())
            return;
        QMetaObject::invokeMethod(self.data(), [self, file, info, ready, sha]() {
            if (self.isNull())
                return;
            if (sha.isEmpty()) {
                ready(false, Info());
                return;
            }
            QString id;
            for (int i = 0; i < 4; ++i)
                id += QStringLiteral("%1").arg(QRandomGenerator::system()->generate(), 8, 16, QLatin1Char('0'));
            Entry entry;
            entry.path = file;
            entry.size = info.size();
            entry.expires = QDateTime::currentDateTime().addSecs(kLifetimeMinutes * 60);
            self->entries.insert(id, entry);
            Info out;
            out.id = id;
            out.size = entry.size;
            out.sha256 = sha;
            ready(true, out);
        }, Qt::QueuedConnection);
    }).detach();
}

void PackageShare::unshare(const QString &id)
{
    entries.remove(id);
}

bool PackageShare::isShared(const QString &id) const
{
    const auto it = entries.constFind(id);
    return it != entries.constEnd() && it->expires > QDateTime::currentDateTime();
}

bool PackageShare::serve(QTcpSocket *socket, const QString &id)
{
    if (!isShared(id))
        return false;
    const Entry entry = entries.value(id);
    auto *file = new QFile(entry.path, socket);
    if (!file->open(QIODevice::ReadOnly) || file->size() != entry.size) {
        file->deleteLater();
        return false;
    }
    socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/vnd.android.package-archive\r\n"
                  "X-FUP-Contract: 2\r\nContent-Length: " + QByteArray::number(entry.size)
                  + "\r\nConnection: close\r\n\r\n");
    auto sent = std::make_shared<qint64>(0);
    auto pump = [this, socket, file, sent, id, total = entry.size]() {
        while (socket->bytesToWrite() < kBuffered && !file->atEnd()) {
            const QByteArray chunk = file->read(kChunk);
            if (chunk.isEmpty())
                break;
            socket->write(chunk);
            *sent += chunk.size();
        }
        emit progress(id, *sent, total);
        if (file->atEnd() && socket->bytesToWrite() == 0)
            socket->disconnectFromHost();
    };
    connect(socket, &QTcpSocket::bytesWritten, this, pump);
    pump();
    return true;
}
