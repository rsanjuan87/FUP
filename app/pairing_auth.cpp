#include "pairing_auth.h"

#include <QByteArray>
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QRandomGenerator>
#include <QRegularExpression>

namespace PairingAuth {

QString generateToken()
{
    QByteArray raw(32, 0);
    QRandomGenerator *generator = QRandomGenerator::system();
    for (int offset = 0; offset < raw.size(); offset += 4) {
        const quint32 word = generator->generate();
        for (int i = 0; i < 4; ++i)
            raw[offset + i] = static_cast<char>((word >> (8 * i)) & 0xff);
    }
    return QString::fromLatin1(
        raw.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

bool isWellFormedToken(const QString &token)
{
    static const QRegularExpression pattern(
        QRegularExpression::anchoredPattern(QStringLiteral("[A-Za-z0-9_-]{43}")));
    return pattern.match(token).hasMatch();
}

bool constantTimeEquals(const QString &a, const QString &b)
{
    const QByteArray ha = QCryptographicHash::hash(a.toUtf8(), QCryptographicHash::Sha256);
    const QByteArray hb = QCryptographicHash::hash(b.toUtf8(), QCryptographicHash::Sha256);
    unsigned char diff = ha.size() == hb.size() ? 0 : 1;
    const int length = qMin(ha.size(), hb.size());
    for (int i = 0; i < length; ++i)
        diff |= static_cast<unsigned char>(ha.at(i) ^ hb.at(i));
    return diff == 0;
}

qint64 monotonicMs()
{
    static QElapsedTimer clock = [] {
        QElapsedTimer t;
        t.start();
        return t;
    }();
    return clock.elapsed();
}

} // namespace PairingAuth

void AuthFailureLimiter::prune()
{
    const qint64 now = PairingAuth::monotonicMs();
    while (!failures.isEmpty() && now - failures.first() > kWindowMs)
        failures.removeFirst();
    if (failures.size() < kMaxFailures)
        warned = false;
}

bool AuthFailureLimiter::recordFailure()
{
    prune();
    // Keep the list bounded while an attacker keeps hammering.
    if (failures.size() < kMaxFailures * 4)
        failures.append(PairingAuth::monotonicMs());
    return failures.size() >= kMaxFailures;
}

bool AuthFailureLimiter::isBlocked()
{
    prune();
    return failures.size() >= kMaxFailures;
}

bool AuthFailureLimiter::takeWarning()
{
    if (!isBlocked() || warned)
        return false;
    warned = true;
    return true;
}
