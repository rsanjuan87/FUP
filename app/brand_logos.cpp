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
#include <QImage>
#include <QPoint>
#include <QVector>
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
    // Some logos are an SVG wrapper around an embedded PNG (<image href="data:image/png;base64,...">),
    // which Qt's SVG renderer leaves blank: draw the embedded bitmap directly.
    QImage embedded;
    {
        QFile f(cachePath(brandId));
        if (f.open(QIODevice::ReadOnly)) {
            const QByteArray svg = f.read(kMaxLogoBytes + 1);
            const int at = svg.indexOf("data:image/");
            if (at >= 0) {
                const int comma = svg.indexOf("base64,", at);
                const int end = comma < 0 ? -1 : svg.indexOf('"', comma);
                if (comma >= 0 && end > comma)
                    embedded.loadFromData(QByteArray::fromBase64(svg.mid(comma + 7, end - comma - 7)));
            }
        }
    }
    if (!embedded.isNull()) {
        // Remove a white (or near white) backdrop connected to the border, so the logo sits
        // on any card colour. Flood fill from the edges; white inside the logo stays.
        embedded = embedded.convertToFormat(QImage::Format_ARGB32);
        const int w = embedded.width(), h = embedded.height();
        // Pixels reachable from the border that are mostly white: the backdrop and the anti-aliased
        // halo of the logo edge. Each gets an alpha from its distance to white, with the colour
        // un-blended from white, so the edge stays clean on any card colour.
        auto minChannel = [&](int x, int y) {
            const QRgb p = embedded.pixel(x, y);
            if (qAlpha(p) < 20)
                return 255;
            return qMin(qRed(p), qMin(qGreen(p), qBlue(p)));
        };
        QVector<char> seen(w * h, 0);
        QVector<QPoint> stack;
        auto push = [&](int x, int y) {
            if (x < 0 || y < 0 || x >= w || y >= h || seen[y * w + x] || minChannel(x, y) < 150)
                return;
            seen[y * w + x] = 1;
            stack.append(QPoint(x, y));
        };
        for (int x = 0; x < w; ++x) { push(x, 0); push(x, h - 1); }
        for (int y = 0; y < h; ++y) { push(0, y); push(w - 1, y); }
        while (!stack.isEmpty()) {
            const QPoint pt = stack.takeLast();
            const QRgb p = embedded.pixel(pt);
            const int m = minChannel(pt.x(), pt.y());
            if (m >= 250 || qAlpha(p) < 20) {
                embedded.setPixel(pt, qRgba(0, 0, 0, 0));
            } else {
                const qreal a = (255.0 - m) / 255.0;
                auto unblend = [a](int c) { return qBound(0, qRound((c - 255.0 * (1.0 - a)) / a), 255); };
                embedded.setPixel(pt, qRgba(unblend(qRed(p)), unblend(qGreen(p)), unblend(qBlue(p)),
                                            qRound(a * 255)));
            }
            push(pt.x() + 1, pt.y()); push(pt.x() - 1, pt.y());
            push(pt.x(), pt.y() + 1); push(pt.x(), pt.y() - 1);
        }

        // The Xiaomi asset is a white mark on an opaque orange tile. The white border pass above
        // removes the outer matte; now strip the dominant orange tile and retain the white mark.
        if (brandId == QLatin1String("xiaomi")) {
            QHash<QRgb, int> colorCounts;
            for (int y = 0; y < h; ++y) {
                for (int x = 0; x < w; ++x) {
                    const QRgb p = embedded.pixel(x, y);
                    if (qAlpha(p) >= 20 && minChannel(x, y) < 240)
                        ++colorCounts[p];
                }
            }

            QRgb background = 0;
            int backgroundCount = 0;
            for (auto it = colorCounts.cbegin(); it != colorCounts.cend(); ++it) {
                if (it.value() > backgroundCount) {
                    background = it.key();
                    backgroundCount = it.value();
                }
            }

            if (backgroundCount >= (w * h) / 8) {
                const qreal bgR = qRed(background);
                const qreal bgG = qGreen(background);
                const qreal bgB = qBlue(background);
                const qreal toWhiteR = 255.0 - bgR;
                const qreal toWhiteG = 255.0 - bgG;
                const qreal toWhiteB = 255.0 - bgB;
                const qreal denominator = toWhiteR * toWhiteR + toWhiteG * toWhiteG
                                          + toWhiteB * toWhiteB;
                if (denominator > 0.0) {
                    for (int y = 0; y < h; ++y) {
                        for (int x = 0; x < w; ++x) {
                            const QRgb p = embedded.pixel(x, y);
                            if (qAlpha(p) < 20)
                                continue;
                            const qreal coverage = qBound(0.0,
                                ((qRed(p) - bgR) * toWhiteR + (qGreen(p) - bgG) * toWhiteG
                                 + (qBlue(p) - bgB) * toWhiteB) / denominator,
                                1.0);
                            const int alpha = qRound(qAlpha(p) * coverage);
                            embedded.setPixel(x, y, alpha < 5 ? qRgba(0, 0, 0, 0)
                                                               : qRgba(255, 255, 255, alpha));
                        }
                    }
                }
            }
        }
    }
    QSvgRenderer renderer(cachePath(brandId));
    if (embedded.isNull() && !renderer.isValid())
        return QPixmap();
    const qreal dpr = devicePixelRatio > 0 ? devicePixelRatio : 1.0;
    const int px = qRound(size * dpr);
    QPixmap out(px, px);
    out.fill(Qt::transparent);
    // Keep the logo proportions and center it on the square canvas.
    QSizeF logoSize = embedded.isNull() ? renderer.viewBoxF().size() : QSizeF(embedded.size());
    if (logoSize.isEmpty() && embedded.isNull())
        logoSize = QSizeF(renderer.defaultSize());
    QRectF target(0, 0, px, px);
    if (!logoSize.isEmpty()) {
        const QSizeF fitted = logoSize.scaled(QSizeF(px, px), Qt::KeepAspectRatio);
        target = QRectF((px - fitted.width()) / 2.0, (px - fitted.height()) / 2.0,
                        fitted.width(), fitted.height());
    }
    QPainter painter(&out);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    if (!embedded.isNull())
        painter.drawImage(target, embedded);
    else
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
