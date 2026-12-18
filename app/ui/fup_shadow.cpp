#include "fup_shadow.h"

#include <QHash>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QtMath>
#include <vector>

namespace {

struct Layer {
    qreal dy;
    qreal blur;
    qreal alpha;
};

std::vector<Layer> layers(FupTheme::Elevation e)
{
    switch (e) {
    case FupTheme::Elevation::E0: return {};
    case FupTheme::Elevation::E1: return {{1, 3, 0.08}, {0, 1, 0.06}};
    case FupTheme::Elevation::E2: return {{8, 24, 0.18}};
    case FupTheme::Elevation::E3: return {{20, 50, 0.30}};
    }
    return {};
}

// One horizontal or vertical box blur pass over the alpha channel (premultiplied black pixels).
void boxBlurPass(quint32 *px, int w, int h, int r, bool horizontal)
{
    if (r < 1)
        return;
    const int len = horizontal ? w : h;
    const int lines = horizontal ? h : w;
    const int stride = horizontal ? 1 : w;
    const int lineStride = horizontal ? w : 1;
    std::vector<int> tmp(len);
    const int win = 2 * r + 1;
    for (int l = 0; l < lines; ++l) {
        quint32 *base = px + l * lineStride;
        int sum = 0;
        for (int i = -r; i <= r; ++i)
            sum += (i >= 0 && i < len) ? int(base[i * stride] >> 24) : 0;
        for (int i = 0; i < len; ++i) {
            tmp[i] = sum / win;
            const int add = i + r + 1, rem = i - r;
            sum += (add < len ? int(base[add * stride] >> 24) : 0);
            sum -= (rem >= 0 ? int(base[rem * stride] >> 24) : 0);
        }
        for (int i = 0; i < len; ++i)
            base[i * stride] = quint32(tmp[i]) << 24;
    }
}

void gaussianApprox(QImage &img, qreal sigma)
{
    if (sigma < 0.3)
        return;
    // Three box blurs approximate a gaussian (W3C / Kovesi widths).
    const qreal wIdeal = qSqrt(12.0 * sigma * sigma / 3.0 + 1.0);
    int wl = int(qFloor(wIdeal));
    if (wl % 2 == 0)
        --wl;
    const int wu = wl + 2;
    const qreal mIdeal = (12.0 * sigma * sigma - 3.0 * wl * wl - 12.0 * wl - 9.0) / (-4.0 * wl - 12.0);
    const int m = qRound(mIdeal);
    quint32 *px = reinterpret_cast<quint32 *>(img.bits());
    const int w = img.width(), h = img.height();
    for (int pass = 0; pass < 3; ++pass) {
        const int size = pass < m ? wl : wu;
        const int r = (size - 1) / 2;
        boxBlurPass(px, w, h, r, true);
        boxBlurPass(px, w, h, r, false);
    }
}

struct Patch {
    QPixmap pixmap;
    int edge = 0; // logical size of each corner slice
};

QHash<QString, Patch> &cache()
{
    static QHash<QString, Patch> c;
    return c;
}

// Builds the nine-patch for (radius, blur, alpha): a rounded rect of 2*(corner)+2 logical px with
// the blur margin around it.
const Patch &patch(qreal radius, qreal blur, qreal alpha, qreal dpr)
{
    const QString key = QStringLiteral("%1|%2|%3|%4").arg(radius).arg(blur).arg(alpha).arg(dpr);
    auto it = cache().find(key);
    if (it != cache().end())
        return *it;
    const int ext = int(qCeil(blur * 1.5));
    const int corner = int(qCeil(radius)) + ext;
    const int body = 2 * corner + 2;       // logical size of the opaque rounded rect
    const int total = body + 2 * ext;
    const int px = int(qCeil(total * dpr));
    QImage img(px, px, QImage::Format_ARGB32_Premultiplied);
    img.fill(0);
    {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.scale(dpr, dpr);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 255));
        p.drawRoundedRect(QRectF(ext, ext, body, body), radius, radius);
    }
    gaussianApprox(img, blur * dpr / 2.0);
    // Apply alpha.
    quint32 *bits = reinterpret_cast<quint32 *>(img.bits());
    const int n = img.width() * img.height();
    for (int i = 0; i < n; ++i) {
        const quint32 a = quint32(qRound((bits[i] >> 24) * alpha));
        bits[i] = a << 24;
    }
    Patch pa;
    pa.pixmap = QPixmap::fromImage(img);
    pa.pixmap.setDevicePixelRatio(dpr);
    pa.edge = corner + ext;
    return cache().insert(key, pa).value();
}

void drawLayer(QPainter *p, const QRectF &body, qreal radius, const Layer &l, qreal alphaScale)
{
    const qreal dpr = p->device()->devicePixelRatioF();
    const Patch &pa = patch(radius, l.blur, l.alpha * alphaScale, dpr);
    const int ext = int(qCeil(l.blur * 1.5));
    const QRectF target = body.translated(0, l.dy).adjusted(-ext, -ext, ext, ext);
    const int e = pa.edge;
    const qreal pw = pa.pixmap.width(); // device px
    const qreal sliceDev = e * dpr;
    if (target.width() < 2 * e || target.height() < 2 * e) {
        // Too small for the nine-patch: draw the whole patch scaled (rare: tiny thumbs).
        p->drawPixmap(target, pa.pixmap, QRectF(0, 0, pw, pw));
        return;
    }
    const qreal midSrc = pw - 2 * sliceDev;
    const qreal x0 = target.left(), x1 = target.left() + e, x2 = target.right() - e, x3 = target.right();
    const qreal y0 = target.top(), y1 = target.top() + e, y2 = target.bottom() - e, y3 = target.bottom();
    const qreal s1 = sliceDev, s2 = sliceDev + midSrc;
    auto blit = [&](qreal tx, qreal ty, qreal tw, qreal th, qreal sx, qreal sy, qreal sw, qreal sh) {
        p->drawPixmap(QRectF(tx, ty, tw, th), pa.pixmap, QRectF(sx, sy, sw, sh));
    };
    blit(x0, y0, e, e, 0, 0, s1, s1);
    blit(x1, y0, x2 - x1, e, s1, 0, midSrc, s1);
    blit(x2, y0, e, e, s2, 0, s1, s1);
    blit(x0, y1, e, y2 - y1, 0, s1, s1, midSrc);
    blit(x1, y1, x2 - x1, y2 - y1, s1, s1, midSrc, midSrc);
    blit(x2, y1, e, y2 - y1, s2, s1, s1, midSrc);
    blit(x0, y2, e, e, 0, s2, s1, s1);
    blit(x1, y2, x2 - x1, e, s1, s2, midSrc, s1);
    blit(x2, y2, e, e, s2, s2, s1, s1);
}

} // namespace

int FupShadow::margin(FupTheme::Elevation level)
{
    int m = 0;
    for (const Layer &l : layers(level))
        m = qMax(m, int(qCeil(l.blur * 1.5 + qAbs(l.dy))));
    return m;
}

void FupShadow::paint(QPainter *p, const QRectF &body, qreal radius, FupTheme::Elevation level)
{
    const std::vector<Layer> ls = layers(level);
    if (ls.empty())
        return;
    const bool dark = FupTheme::isDark();
    p->save();
    p->setRenderHint(QPainter::SmoothPixmapTransform, true);
    for (const Layer &l : ls)
        drawLayer(p, body, radius, l, dark ? (l.alpha + 0.12) / l.alpha : 1.0);
    p->restore();
}

void FupShadow::paintRim(QPainter *p, const QRectF &body, qreal radius)
{
    if (!FupTheme::isDark())
        return;
    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);
    p->setClipRect(QRectF(body.left(), body.top(), body.width(), radius + 1.0));
    p->setPen(QPen(QColor(255, 255, 255, 20), 1.0));
    p->setBrush(Qt::NoBrush);
    p->drawRoundedRect(body.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    p->restore();
}
