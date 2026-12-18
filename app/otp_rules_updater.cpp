#include "otp_rules_updater.h"

#include "config.h"
#include "otp_detector.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <QtDebug>

namespace {
constexpr qint64 kMaxDownloadBytes = 256 * 1024;
constexpr qint64 kCheckIntervalSecs = 20 * 60 * 60;
constexpr int kTimerMs = 6 * 60 * 60 * 1000;
constexpr int kRequestTimeoutMs = 15000;
}

OtpRulesUpdater::OtpRulesUpdater(Config *config, QObject *parent)
    : QObject(parent), config(config)
{
    timer.setInterval(kTimerMs);
    connect(&timer, &QTimer::timeout, this, &OtpRulesUpdater::checkNow);
}

QString OtpRulesUpdater::defaultUrl()
{
    return QStringLiteral("https://github.com/rsanjuan87/FUP/releases/latest/download/otp_rules.json");
}

QString OtpRulesUpdater::cachePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
           + QStringLiteral("/otp_rules.json");
}

bool OtpRulesUpdater::enabled() const
{
    return config != nullptr && config->uiSetting(QStringLiteral("otp/remoteRules"), true).toBool();
}

void OtpRulesUpdater::start()
{
    // Rules downloaded earlier are used before any network check (and offline).
    QFile cached(cachePath());
    if (cached.open(QIODevice::ReadOnly) && !install(cached.read(300 * 1024), false))
        qInfo() << "cached OTP rules not used";
    timer.start();
    QTimer::singleShot(8000, this, &OtpRulesUpdater::checkNow);
}

void OtpRulesUpdater::checkNow()
{
    if (!enabled())
        return;
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    if (now - config->uiSetting(QStringLiteral("otp/rulesCheckedAt"), 0).toLongLong() < kCheckIntervalSecs)
        return;
    QUrl url(config->uiSetting(QStringLiteral("otp/rulesUrl"), defaultUrl()).toString());
    // Only https: the file decides what is copied to the clipboard.
    if (url.scheme() != QLatin1String("https") || url.host().isEmpty())
        return;
    if (network == nullptr)
        network = new QNetworkAccessManager(this);
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(kRequestTimeoutMs);
    request.setRawHeader("User-Agent", "FUP");
    QNetworkReply *reply = network->get(request);
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
        if (received > kMaxDownloadBytes)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply]() { finished(reply); });
}

void OtpRulesUpdater::finished(QNetworkReply *reply)
{
    reply->deleteLater();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (reply->error() != QNetworkReply::NoError && status != 404)
        return;   // offline or failed: retried on the next start or timer tick
    config->setUiSetting(QStringLiteral("otp/rulesCheckedAt"), QDateTime::currentSecsSinceEpoch());
    if (status != 200)
        return;
    if (!install(reply->read(kMaxDownloadBytes + 1), true))
        qInfo() << "downloaded OTP rules not installed";
}

bool OtpRulesUpdater::install(const QByteArray &json, bool writeCache)
{
    OtpRules rules;
    QString error;
    if (!OtpRules::parse(json, &rules, &error)) {
        qWarning() << "OTP rules rejected:" << error;
        return false;
    }
    if (rules.version <= OtpDetector::activeRules().version)
        return false;
    // The new rules must keep every case of this build working, and their own cases.
    const OtpRules &bundled = OtpDetector::bundledRules();
    QString failure;
    if (!rules.passes(bundled.tests, &failure) || !rules.passes(rules.tests, &failure)) {
        qWarning() << "OTP rules rejected, failed test:" << failure;
        return false;
    }
    OtpDetector::setActiveRules(rules);
    qInfo() << "OTP rules updated to version" << rules.version;
    if (writeCache) {
        QDir().mkpath(QFileInfo(cachePath()).absolutePath());
        QSaveFile file(cachePath());
        if (file.open(QIODevice::WriteOnly)) {
            file.write(json);
            file.commit();
        }
    }
    return true;
}
