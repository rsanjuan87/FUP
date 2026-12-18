#include "fup_segmented.h"

#include "fup_icon.h"
#include "fup_shadow.h"

#include <QFontMetricsF>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QtMath>

FupSegmented::FupSegmented(QWidget *parent) : FupControl(parent)
{
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setScaleOnPress(false);
    m_thumb = new SpringAnimation(this, springs::Default);
    connect(m_thumb, &SpringAnimation::valueChanged, this, qOverload<>(&QWidget::update));
}

void FupSegmented::setSegments(const QVector<Segment> &segments)
{
    m_segments = segments;
    m_current = qBound(0, m_current, qMax(0, segments.size() - 1));
    m_thumb->setValue(m_current);
    updateGeometry();
    update();
}

qreal FupSegmented::segmentWidth() const
{
    const QFontMetricsF fm(FupTheme::font(FupTheme::Role::Headline));
    qreal w = 0;
    for (const Segment &s : m_segments) {
        qreal sw = 24;
        if (!s.text.isEmpty())
            sw += fm.horizontalAdvance(s.text);
        if (!s.iconName.isEmpty())
            sw += 16 + (s.text.isEmpty() ? 0 : 6);
        if (s.text.isEmpty())
            sw = qMax<qreal>(sw, 44);
        w = qMax(w, sw);
    }
    return qCeil(qMax<qreal>(w, 48));
}

QSize FupSegmented::sizeHint() const
{
    const int i = focusInset();
    return QSize(qCeil(segmentWidth() * m_segments.size()) + 4 + 2 * i, 28 + 2 * i);
}

void FupSegmented::setCurrentIndex(int index, bool animated)
{
    index = qBound(0, index, qMax(0, m_segments.size() - 1));
    m_current = index;
    if (animated)
        m_thumb->animateTo(index);
    else
        m_thumb->setValue(index);
    update();
}

int FupSegmented::segmentAt(const QPointF &pos) const
{
    if (m_segments.isEmpty())
        return -1;
    const QRectF body = bodyRect();
    if (!body.contains(pos))
        return -1;
    const qreal sw = (body.width() - 4.0) / m_segments.size();
    return qBound(0, int((pos.x() - body.left() - 2.0) / sw), m_segments.size() - 1);
}

void FupSegmented::select(int index)
{
    if (index < 0 || index >= m_segments.size() || index == m_current)
        return;
    m_current = index;
    m_thumb->animateTo(index);
    emit currentIndexChanged(index);
    update();
}

void FupSegmented::mousePressEvent(QMouseEvent *event)
{
    m_pressIndex = segmentAt(event->localPos());
    FupControl::mousePressEvent(event);
}

void FupSegmented::mouseReleaseEvent(QMouseEvent *event)
{
    const int idx = segmentAt(event->localPos());
    if (idx != m_pressIndex)
        m_pressIndex = -1;
    FupControl::mouseReleaseEvent(event);
}

void FupSegmented::mouseMoveEvent(QMouseEvent *event)
{
    const int idx = segmentAt(event->localPos());
    if (idx != m_hoverIndex) {
        m_hoverIndex = idx;
        update();
    }
    FupControl::mouseMoveEvent(event);
}

void FupSegmented::leaveEvent(QEvent *event)
{
    m_hoverIndex = -1;
    FupControl::leaveEvent(event);
    update();
}

void FupSegmented::activate()
{
    if (m_pressIndex >= 0)
        select(m_pressIndex);
    m_pressIndex = -1;
}

void FupSegmented::keyPressEvent(QKeyEvent *event)
{
    const bool rtl = layoutDirection() == Qt::RightToLeft;
    if (event->key() == Qt::Key_Left || event->key() == Qt::Key_Right) {
        const int dir = (event->key() == Qt::Key_Right) != rtl ? 1 : -1;
        select(m_current + dir);
        event->accept();
        return;
    }
    FupControl::keyPressEvent(event);
}

void FupSegmented::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QRectF body = bodyRect();
    using T = FupTheme::Token;
    beginBody(p, body);
    p.setPen(Qt::NoPen);
    p.setBrush(FupTheme::color(T::Fill));
    p.drawRoundedRect(body, 8, 8);
    if (FupTheme::highContrast()) {
        p.setPen(QPen(FupTheme::color(T::Label), 2));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(body.adjusted(1, 1, -1, -1), 7, 7);
        p.setPen(Qt::NoPen);
    }
    if (m_segments.isEmpty()) {
        endBody(p);
        return;
    }
    const qreal sw = (body.width() - 4.0) / m_segments.size();
    const qreal pos = m_thumb->value();
    const QRectF thumb(body.left() + 2.0 + sw * pos, body.top() + 2.0, sw, body.height() - 4.0);
    // Thumb: secondaryBackground with a small shadow; in dark mode a lighter grey like the system.
    FupShadow::paint(&p, thumb, 6, FupTheme::Elevation::E1);
    p.setPen(Qt::NoPen);
    p.setBrush(FupTheme::isDark() ? QColor(0x63, 0x63, 0x66) : FupTheme::color(T::SecondaryBackground));
    p.drawRoundedRect(thumb, 6, 6);
    FupShadow::paintRim(&p, thumb, 6);
    if (FupTheme::highContrast()) {
        p.setPen(QPen(FupTheme::color(T::Label), 2));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(thumb.adjusted(1, 1, -1, -1), 5, 5);
    }

    const QFont font = FupTheme::font(FupTheme::Role::Headline);
    const QFontMetricsF fm(font);
    p.setFont(font);
    const qreal dpr = devicePixelRatioF();
    for (int i = 0; i < m_segments.size(); ++i) {
        const Segment &s = m_segments.at(i);
        const QRectF cell(body.left() + 2.0 + sw * i, body.top() + 2.0, sw, body.height() - 4.0);
        const qreal sel = qBound<qreal>(0.0, 1.0 - qAbs(pos - i), 1.0);
        QColor fg = FupTheme::mix(FupTheme::color(T::SecondaryLabel), FupTheme::color(T::Label), sel);
        if (i == m_hoverIndex && sel < 0.5)
            fg = FupTheme::mix(fg, FupTheme::color(T::Label), 0.5);
        const bool hasIcon = !s.iconName.isEmpty();
        const bool hasText = !s.text.isEmpty();
        const qreal tw = hasText ? fm.horizontalAdvance(s.text) : 0;
        const qreal cw = (hasIcon ? 16 : 0) + (hasIcon && hasText ? 6 : 0) + tw;
        qreal x = cell.left() + (cell.width() - cw) / 2.0;
        if (hasIcon) {
            const QPixmap pm = FupIcon::pixmap(s.iconName, 16, fg, dpr);
            p.drawPixmap(QPointF(qRound(x * dpr) / dpr, qRound((cell.top() + (cell.height() - 16) / 2.0) * dpr) / dpr), pm);
            x += 16 + (hasText ? 6 : 0);
        }
        if (hasText) {
            p.setPen(fg);
            const qreal base = cell.top() + (cell.height() - fm.height()) / 2.0 + fm.ascent();
            p.drawText(QPointF(x, base), s.text);
        }
    }
    endBody(p);
    paintFocus(p, body, 8);
}
