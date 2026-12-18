#include "fup_icon.h"

#include <QFile>
#include <QHash>
#include <QPainter>
#include <QSvgRenderer>
#include <QtMath>

namespace {

QHash<QString, QPixmap> &cache()
{
    static QHash<QString, QPixmap> c;
    return c;
}

QHash<QString, QSvgRenderer *> &renderers()
{
    static QHash<QString, QSvgRenderer *> r;
    return r;
}

QSvgRenderer *renderer(const QString &name)
{
    auto &r = renderers();
    auto it = r.find(name);
    if (it != r.end())
        return *it;
    const QString path = QStringLiteral(":/fupui/icons/%1.svg").arg(name);
    QSvgRenderer *rend = nullptr;
    if (QFile::exists(path)) {
        rend = new QSvgRenderer(path);
        if (!rend->isValid()) {
            delete rend;
            rend = nullptr;
        }
    }
    r.insert(name, rend);
    return rend;
}

} // namespace

bool FupIcon::exists(const QString &name)
{
    return renderer(name) != nullptr;
}

QPixmap FupIcon::pixmap(const QString &name, int size, const QColor &color, qreal dpr)
{
    const QString key = QStringLiteral("%1|%2|%3|%4").arg(name).arg(size).arg(color.name(QColor::HexArgb)).arg(dpr);
    auto it = cache().constFind(key);
    if (it != cache().constEnd())
        return *it;
    QSvgRenderer *r = renderer(name);
    if (!r || size <= 0)
        return QPixmap();
    const int px = qCeil(size * dpr);
    QImage img(px, px, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);
        r->render(&p, QRectF(0, 0, px, px));
        p.setCompositionMode(QPainter::CompositionMode_SourceIn);
        p.fillRect(img.rect(), color);
    }
    QPixmap pm = QPixmap::fromImage(img);
    pm.setDevicePixelRatio(dpr);
    if (cache().size() > 600)
        cache().clear();
    cache().insert(key, pm);
    return pm;
}

QIcon FupIcon::icon(const QString &name, int size, const QColor &color)
{
    QIcon ic;
    ic.addPixmap(pixmap(name, size, color, 1.0));
    ic.addPixmap(pixmap(name, size, color, 2.0));
    return ic;
}

QImage FupIcon::padToSquare(const QImage &src, qreal marginFraction, bool upscale)
{
    if (src.isNull())
        return src;
    QImage s = src;
    if (upscale && qMax(s.width(), s.height()) < 512) {
        const qreal f = 1024.0 / qMax(s.width(), s.height());
        s = s.scaled(qRound(s.width() * f), qRound(s.height() * f), Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    const int side = qMax(s.width(), s.height());
    const int margin = qRound(side * marginFraction);
    const int full = side + 2 * margin;
    QImage out(full, full, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.drawImage((full - s.width()) / 2, (full - s.height()) / 2, s);
    return out;
}
