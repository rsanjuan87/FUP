#include "brand_logos.h"

#include "brand_catalog.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <QSvgRenderer>
#include <QPainter>
#include <QTimer>
#include <QXmlStreamReader>

namespace {
// The response comes from a third party: keep it small and treat it as untrusted.
constexpr qint64 kMaxLogoBytes = 256 * 1024;
constexpr int kTransferTimeoutMs = 15000;

// Backoff between attempts after a transient failure (1, 5, 30 min); one retry per entry.
#ifndef FUP_BRAND_RETRY_DELAYS_MS
#define FUP_BRAND_RETRY_DELAYS_MS 60 * 1000, 5 * 60 * 1000, 30 * 60 * 1000
#endif
constexpr int kRetryDelaysMs[] = {FUP_BRAND_RETRY_DELAYS_MS};
constexpr int kMaxRetries = int(sizeof(kRetryDelaysMs) / sizeof(kRetryDelaysMs[0]));

// True when the payload is a well formed SVG document without active or external content.
bool isSafeSvg(const QByteArray &data)
{
    QXmlStreamReader xml(data);
    bool sawRoot = false;
    while (!xml.atEnd()) {
        const QXmlStreamReader::TokenType token = xml.readNext();
        if (token == QXmlStreamReader::DTD)
            return false; // no DOCTYPE / entity definitions
        if (token != QXmlStreamReader::StartElement)
            continue;
        const QStringRef name = xml.name();
        if (!sawRoot) {
            if (name != QLatin1String("svg"))
                return false;
            sawRoot = true;
            continue;
        }
        if (name == QLatin1String("script") || name == QLatin1String("foreignObject"))
            return false;
        if (name == QLatin1String("image")) {
            // Only embedded images are accepted; never a path or URL.
            QString href = xml.attributes().value(QStringLiteral("href")).toString();
            if (href.isEmpty())
                href = xml.attributes().value(QStringLiteral("http://www.w3.org/1999/xlink"),
                                              QStringLiteral("href")).toString();
            if (!href.startsWith(QLatin1String("data:"), Qt::CaseInsensitive))
                return false;
        }
    }
    return sawRoot && !xml.hasError();
}
}

BrandLogos::BrandLogos(QObject *parent) : QObject(parent) {}

QString BrandLogos::cacheDir() const
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/brands");
}

QString BrandLogos::cachePath(const QString &brandId) const
{
    if (brandId.isEmpty() || brandId.contains(QLatin1Char('/')) || brandId.contains(QLatin1Char('\\'))
        || brandId.contains(QStringLiteral("..")))
        return QString();
    return cacheDir() + QLatin1Char('/') + brandId + QStringLiteral(".svg");
}

bool BrandLogos::hasLogo(const QString &brandId) const
{
    const QString path = cachePath(brandId);
    return !path.isEmpty() && QFileInfo::exists(path) && QFileInfo(path).size() > 16;
}

QPixmap BrandLogos::pixmap(const QString &brandId, int size, qreal devicePixelRatio) const
{
    if (size <= 0 || !hasLogo(brandId))
        return QPixmap();
    QSvgRenderer renderer(cachePath(brandId));
    if (!renderer.isValid())
        return QPixmap();
    const qreal dpr = devicePixelRatio > 0 ? devicePixelRatio : 1.0;
    const int px = qRound(size * dpr);
    QPixmap out(px, px);
    out.fill(Qt::transparent);
    // Keep the logo proportions and center it on the square canvas.
    QSizeF logoSize = renderer.viewBoxF().size();
    if (logoSize.isEmpty())
        logoSize = QSizeF(renderer.defaultSize());
    QRectF target(0, 0, px, px);
    if (!logoSize.isEmpty()) {
        const QSizeF fitted = logoSize.scaled(QSizeF(px, px), Qt::KeepAspectRatio);
        target = QRectF((px - fitted.width()) / 2.0, (px - fitted.height()) / 2.0,
                        fitted.width(), fitted.height());
    }
    QPainter painter(&out);
    painter.setRenderHint(QPainter::Antialiasing);
    renderer.render(&painter, target);
    painter.end();
    out.setDevicePixelRatio(dpr);
    return out;
}

void BrandLogos::ensure(const QString &brandId, const QString &domain)
{
    if (brandId.isEmpty() || domain.isEmpty() || hasLogo(brandId)
        || m_inFlight.contains(brandId) || m_retryPending.contains(brandId)
        || m_attempted.contains(brandId))
        return;
    fetch(brandId, domain);
}

void BrandLogos::scheduleRetry(const QString &brandId, const QString &domain)
{
    const int failures = m_failures.value(brandId, 0);
    if (failures >= kMaxRetries) {
        m_attempted.insert(brandId); // retries used up: stop until the app restarts
        return;
    }
    m_failures.insert(brandId, failures + 1);
    m_retryPending.insert(brandId);
    QTimer::singleShot(kRetryDelaysMs[failures], this, [this, brandId, domain]() {
        m_retryPending.remove(brandId);
        if (!hasLogo(brandId))
            fetch(brandId, domain);
    });
}

void BrandLogos::fetch(const QString &brandId, const QString &domain)
{
    const QString url = brand_catalog::logoUrl(domain);
    if (url.isEmpty()) {
        m_attempted.insert(brandId);
        return;
    }
    m_inFlight.insert(brandId);
    QNetworkRequest request{QUrl(url)};
    request.setRawHeader("Accept", "image/svg+xml");
    // Never follow a redirect from https to plain http.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setMaximumRedirectsAllowed(3);
    request.setTransferTimeout(kTransferTimeoutMs);
    QNetworkReply *reply = m_network.get(request);
    // Stop reading as soon as the body is larger than we would ever keep.
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64 total) {
        if (received > kMaxLogoBytes || total > kMaxLogoBytes) {
            reply->setProperty("fupTooLarge", true);
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, brandId, domain]() {
        reply->deleteLater();
        m_inFlight.remove(brandId);
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError) {
            const bool tooLarge = reply->property("fupTooLarge").toBool();
            // Definitive: oversized body or a client error other than timeout / rate limit.
            const bool definitive = tooLarge
                || (status >= 400 && status < 500 && status != 408 && status != 429);
            if (definitive)
                m_attempted.insert(brandId);
            else
                scheduleRetry(brandId, domain); // network error, timeout, 5xx, 429
            return;
        }
        const QByteArray data = reply->read(kMaxLogoBytes + 1);
        if (data.isEmpty() || data.size() > kMaxLogoBytes || !isSafeSvg(data)
            || !QSvgRenderer(data).isValid()) {
            m_attempted.insert(brandId); // not a usable SVG: asking again gives the same answer
            return;
        }
        if (!QDir().mkpath(cacheDir()))
            return;
        const QString path = cachePath(brandId);
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
            return;
        m_attempted.insert(brandId);
        m_failures.remove(brandId);
        emit logoChanged(brandId);
    });
}
