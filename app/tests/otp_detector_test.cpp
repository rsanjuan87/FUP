#include <cassert>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include "../notificationhelper.h"
#include "../otp_detector.h"

int main()
{
    OtpResult result = OtpDetector::detect(
        QStringLiteral("Security"),
        QStringLiteral("Your verification code is 482 915. It expires in 10 minutes."));
    assert(result.confidence == OtpConfidence::High);
    assert(result.code == QStringLiteral("482915"));

    result = OtpDetector::detect(
        QStringLiteral("Cuenta"),
        QStringLiteral("Tu código de verificación es A7B-92C"));
    assert(result.confidence == OtpConfidence::High);
    assert(result.code == QStringLiteral("A7B92C"));

    result = OtpDetector::detect(
        QStringLiteral("Login"),
        QStringLiteral("Use 123-456 to verify your login."));
    assert(result.confidence == OtpConfidence::High);
    assert(result.code == QStringLiteral("123456"));

    result = OtpDetector::detect(
        QStringLiteral("Bank"),
        QStringLiteral("Your order 483921 is being processed."));
    assert(result.confidence == OtpConfidence::Low);

    result = OtpDetector::detect(
        QStringLiteral("Shipping"),
        QStringLiteral("Call 5551234567 for tracking 872634"));
    assert(result.confidence == OtpConfidence::Low);

    result = OtpDetector::detect(
        QStringLiteral("Login"),
        QStringLiteral("Use 123456 or 654321 to verify your login."));
    assert(result.confidence == OtpConfidence::Multiple);
    assert(!result.code.isEmpty());

    const char *const highCases[][2] = {
        {"App", "Seu código de verificação é 553821. Não compartilhe."},
        {"App", "Votre code de vérification est 553821"},
        {"App", "Ihr Bestätigungscode lautet 553821"},
        {"App", "Il tuo codice di verifica è 553821"},
        {"App", "G-553821 is your Google verification code"},
        {"App", "<#> 553821 is your OTP. Do not share it."},
        {"App", "Your one-time password: 5538"},
    };
    for (const auto &c : highCases) {
        result = OtpDetector::detect(QString::fromUtf8(c[0]), QString::fromUtf8(c[1]));
        assert(result.confidence == OtpConfidence::High || result.confidence == OtpConfidence::Medium);
        assert(!result.code.isEmpty());
    }

    NotificationHelper notifications(QStringLiteral("device"), nullptr);
    notifications.setRouter([](bool) { return NotificationHelper::Route::Silent; });
    QJsonObject payload;
    payload.insert(QStringLiteral("status"), QStringLiteral("posted"));
    payload.insert(QStringLiteral("key"), QStringLiteral("otp-1"));
    payload.insert(QStringLiteral("NID"), QStringLiteral("1"));
    payload.insert(QStringLiteral("PKGID"), QStringLiteral("example.bank"));
    payload.insert(QStringLiteral("PKGNAME"), QStringLiteral("Bank"));
    payload.insert(QStringLiteral("MSG"), QStringLiteral("Your code is 482915"));
    payload.insert(QStringLiteral("otpContext"), QStringLiteral("Bank verification code: 482915"));
    notifications.parse(QString::fromUtf8(QJsonDocument(QJsonArray{payload}).toJson(QJsonDocument::Compact)),
                         QStringLiteral("device"));
    NotificationHelper::Entry entry;
    assert(notifications.find(QStringLiteral("device/otp-1"), &entry));
    assert(entry.otpContext == QStringLiteral("Bank verification code: 482915"));
    assert(entry.otp.confidence == OtpConfidence::High);
    assert(entry.otp.code == QStringLiteral("482915"));

    payload.insert(QStringLiteral("otpContext"), QString(8193, QLatin1Char('x')));
    notifications.parse(QString::fromUtf8(QJsonDocument(QJsonArray{payload}).toJson(QJsonDocument::Compact)),
                         QStringLiteral("device"));
    assert(notifications.find(QStringLiteral("device/otp-1"), &entry));
    assert(entry.otpContext.size() == 8192);
    return 0;
}
