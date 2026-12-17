#include "fup_badge.h"

#include "fup_icon.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QtMath>

FupBadge::FupBadge(const QString &text, Tone tone, QWidget *parent) : QWidget(parent), m_text(text), m_tone(tone)
{
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setAccessibleName(text);
    connect(FupTheme::instance(), &FupTheme::themeChanged, this, [this]() { updateGeometry(); update(); });
}

void FupBadge::setText(const QString &text)
{
    m_text = text;
    setAccessibleName(text);
    updateGeometry();
    update();
}

void FupBadge::setTone(Tone tone)
{
    m_tone = tone;
    update();
}

void FupBadge::setIconName(const QString &name)
{
    m_icon = name;
    updateGeometry();
    update();
}

void FupBadge::setDot(bool dot)
{
    m_dot = dot;
    updateGeometry();
    update();
}

QFont FupBadge::badgeFont() const
{
    QFont f = FupTheme::font(FupTheme::Role::Caption);
    f.setWeight(QFont::DemiBold);
    return f;
}

QColor FupBadge::toneColor() const
{
    using T = FupTheme::Token;
    switch (m_tone) {
    case Tone::Accent: return FupTheme::color(T::AccentText);
    case Tone::Success: return FupTheme::color(T::Success);
    case Tone::Warning: return FupTheme::color(T::Warning);
    case Tone::Danger: return FupTheme::color(T::Danger);
    case Tone::Neutral: break;
    }
    return FupTheme::color(T::SecondaryLabel);
}

QSize FupBadge::sizeHint() const
{
    const QFontMetricsF fm(badgeFont());
    qreal w = fm.horizontalAdvance(m_text);
    if (m_dot)
        return QSize(qCeil(8 + 6 + w), 18);
    w += 16; // 8 px padding each side
    if (!m_icon.isEmpty())
        w += 12 + (m_text.isEmpty() ? 0 : 4) - (m_text.isEmpty() ? 4 : 0);
    return QSize(qMax(18, qCeil(w)), 18);
}

void FupBadge::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    using T = FupTheme::Token;
    const QColor c = toneColor();
    const QRectF r(rect());
    const QFont f = badgeFont();
    const QFontMetricsF fm(f);
    p.setFont(f);
    const qreal base = r.top() + (r.height() - fm.height()) / 2.0 + fm.ascent();
    if (m_dot) {
        p.setPen(Qt::NoPen);
        p.setBrush(m_tone == Tone::Neutral ? FupTheme::color(T::TertiaryLabel) : (m_tone == Tone::Accent ? FupTheme::color(T::Accent) : c));
        p.drawEllipse(QRectF(0, (r.height() - 8) / 2.0, 8, 8));
        p.setPen(m_tone == Tone::Neutral ? FupTheme::color(T::SecondaryLabel) : c);
        p.drawText(QPointF(14, base), m_text);
        return;
    }
    p.setPen(Qt::NoPen);
    p.setBrush(m_tone == Tone::Neutral ? FupTheme::color(T::Fill) : FupTheme::tint(m_tone == Tone::Accent ? FupTheme::color(T::Accent) : c));
    p.drawRoundedRect(r, r.height() / 2.0, r.height() / 2.0);
    qreal x = 8;
    if (!m_icon.isEmpty()) {
        const qreal dpr = devicePixelRatioF();
        p.drawPixmap(QPointF(x, (r.height() - 12) / 2.0), FupIcon::pixmap(m_icon, 12, c, dpr));
        x += 12 + (m_text.isEmpty() ? 0 : 4);
    }
    p.setPen(c);
    p.drawText(QPointF(x, base), m_text);
}
