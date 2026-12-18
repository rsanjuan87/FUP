#ifndef PAIRING_AUTH_H
#define PAIRING_AUTH_H

#include <QList>
#include <QString>

/// Helpers for the per-device pairing token (contract v2).
namespace PairingAuth {

/// 256 random bits from the system generator, base64url without padding (43 characters).
QString generateToken();

/// True for a string shaped like a generated token (43 characters of [A-Za-z0-9_-]).
bool isWellFormedToken(const QString &token);

/// Compares SHA-256(a) with SHA-256(b) without an early exit, so neither the content nor the
/// length of the secret leaks through timing.
bool constantTimeEquals(const QString &a, const QString &b);

/// Monotonic milliseconds, for rate limits that must not follow the wall clock.
qint64 monotonicMs();

} // namespace PairingAuth

/// Counts authentication failures of one device in a sliding window.
class AuthFailureLimiter
{
public:
    static constexpr int kMaxFailures = 10;
    static constexpr qint64 kWindowMs = 60 * 1000;

    /// Records one failure. Returns true when the device is now over the limit.
    bool recordFailure();
    /// True while there are kMaxFailures or more failures in the window.
    bool isBlocked();
    /// True once per blocked period, so the user sees a single warning.
    bool takeWarning();

private:
    void prune();

    QList<qint64> failures;
    bool warned = false;
};

#endif // PAIRING_AUTH_H
