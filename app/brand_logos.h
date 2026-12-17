#ifndef BRAND_LOGOS_H
#define BRAND_LOGOS_H

#include <QHash>
#include <QNetworkAccessManager>
#include <QPixmap>
#include <QSet>
#include <QString>
#include <QObject>

class QNetworkReply;

/// Fetches brand logos from logoapi.sh (SVG) and caches them under
/// `<AppDataLocation>/brands/<brandId>.svg`. Never blocks the UI; emits logoChanged() when a
/// new logo is stored so cards and headings can repaint.
class BrandLogos : public QObject
{
    Q_OBJECT
public:
    explicit BrandLogos(QObject *parent = nullptr);

    QString cachePath(const QString &brandId) const;
    bool hasLogo(const QString &brandId) const;
    /// Renders the cached SVG at the requested size (empty when not cached or invalid).
    QPixmap pixmap(const QString &brandId, int size, qreal devicePixelRatio) const;
    /// Starts downloading the logo if it is not cached and is not finished or waiting for a
    /// retry. Transient failures (network, timeout, 5xx) retry with a bounded backoff; definitive
    /// ones (404, invalid or oversized content) are not retried during the session.
    void ensure(const QString &brandId, const QString &domain);

signals:
    void logoChanged(const QString &brandId);

private:
    void fetch(const QString &brandId, const QString &domain);
    void scheduleRetry(const QString &brandId, const QString &domain);
    QString cacheDir() const;

    QNetworkAccessManager m_network;
    QSet<QString> m_inFlight;
    QSet<QString> m_attempted;     // finished for this session (stored, definitive failure, retries used up)
    QSet<QString> m_retryPending;  // a retry timer is running
    QHash<QString, int> m_failures; // transient failures so far
};

#endif // BRAND_LOGOS_H
