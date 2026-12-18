#include "fup_button.h"

#include "fup_icon.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>

FupButton::FupButton(const QString &text, Variant variant, QWidget *parent)
    : FupControl(parent), m_text(text), m_variant(variant)
{
    setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    setAccessibleName(text);
    setCursor(Qt::ArrowCursor);
}

void FupButton::setText(const QString &text)
{
    m_text = text;
    if (!m_customA11y)
        setAccessibleName(text);
    updateAutoToolTip();
    updateGeometry();
    update();
}

void FupButton::setIconName(const QString &name)
{
    m_icon = name;
    updateGeometry();
    update();
}

void FupButton::setVariant(Variant variant)
{
    m_variant = variant;
    update();
}

void FupButton::setSize(Size size)
{
    m_size = size;
    if (size == Size::Large && m_minBodyWidth == 0)
        m_minBodyWidth = 140;
    updateGeometry();
    update();
}

void FupButton::setIconOnly(bool iconOnly)
{
    m_iconOnly = iconOnly;
    updateAutoToolTip();
    updateGeometry();
    update();
}

void FupButton::setHighlighted(bool highlighted)
{
    m_highlighted = highlighted;
    update();
}

void FupButton::setMinimumBodyWidth(int width)
{
    m_minBodyWidth = width;
    updateGeometry();
}

void FupButton::setAccessibleLabel(const QString &name)
{
    m_customA11y = true;
    setAccessibleName(name);
    updateAutoToolTip();
}

void FupButton::updateAutoToolTip()
{
    // An explicit setToolTip() (anything that is not our last automatic value) always wins.
    if (!toolTip().isEmpty() && toolTip() != m_autoTip)
        return;
    QString tip;
    if (m_iconOnly) {
        // Icon-only buttons have no visible label: fall back to the accessible name, then the text.
        tip = !accessibleName().isEmpty() ? accessibleName() : m_text;
    } else if (width() > 0) {
        const int avail = int(bodyRect().width()) - 2 * hPadding();
        if (contentWidth() > avail)
            tip = m_text;
    }
    m_autoTip = tip;
    if (toolTip() != tip)
        setToolTip(tip);
}

int FupButton::bodyHeight() const
{
    if (m_iconOnly)
        return 28;
    switch (m_size) {
    case Size::Compact: return 28;
    case Size::Large: return 44;
    default: return 32;
    }
}

int FupButton::hPadding() const
{
    return m_size == Size::Compact ? 12 : 16;
}

qreal FupButton::radius() const
{
    if (m_iconOnly)
        return 8;
    if (m_size == Size::Large)
        return bodyHeight() / 2.0;
    return m_size == Size::Compact ? 8 : 10;
}

int FupButton::contentWidth() const
{
    const QFontMetricsF fm(FupTheme::font(FupTheme::Role::Headline));
    qreal w = 0;
    if (!m_text.isEmpty())
        w += fm.horizontalAdvance(m_text);
    if (!m_icon.isEmpty())
        w += 16 + (m_text.isEmpty() ? 0 : 6);
    return qCeil(w);
}

QSize FupButton::sizeHint() const
{
    const int inset = focusInset();
    if (m_iconOnly)
        return QSize(28 + 2 * inset, 28 + 2 * inset);
    int w = contentWidth() + 2 * hPadding();
    w = qMax(w, m_minBodyWidth);
    w = qMax(w, bodyHeight()); // never narrower than tall
    return QSize(w + 2 * inset, bodyHeight() + 2 * inset);
}

void FupButton::resizeEvent(QResizeEvent *event)
{
    FupControl::resizeEvent(event);
    updateAutoToolTip();
}

void FupButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QRectF body = bodyRect();
    const qreal rad = qMin(radius(), body.height() / 2.0);
    const qreal hov = hoverProgress();
    const bool down = isPressedDown();
    using T = FupTheme::Token;

    QColor fill = Qt::transparent;
    QColor fg = FupTheme::color(T::Label);
    switch (m_variant) {
    case Variant::Primary: {
        const QColor base = FupTheme::primaryFill();
        fill = FupTheme::mix(base, base.lighter(106), hov);
        if (down)
            fill = base.darker(110);
        fg = FupTheme::onColor(base);
        break;
    }
    case Variant::Secondary:
        fill = FupTheme::mix(FupTheme::color(T::Fill), FupTheme::color(T::FillHover), hov);
        if (down)
            fill = FupTheme::color(T::FillPressed);
        break;
    case Variant::Tertiary:
        fg = FupTheme::color(T::AccentText);
        fill = FupTheme::mix(Qt::transparent, FupTheme::tint(FupTheme::color(T::Accent)), hov);
        if (down)
            fill = FupTheme::color(T::Fill);
        break;
    case Variant::Destructive:
        fg = FupTheme::color(T::Danger);
        fill = FupTheme::mix(FupTheme::color(T::Fill), FupTheme::tint(FupTheme::color(T::Danger)), hov);
        if (down)
            fill = FupTheme::color(T::FillPressed);
        break;
    case Variant::DestructiveConfirm: {
        const QColor base = FupTheme::color(T::Danger);
        fill = FupTheme::mix(base, base.lighter(106), hov);
        if (down)
            fill = base.darker(110);
        fg = Qt::white;
        break;
    }
    }
    if (m_highlighted) {
        fill = FupTheme::tint(FupTheme::color(T::Accent));
        fg = FupTheme::color(T::AccentText);
    }
    // A transparent tertiary fill in an transparent-to-Qt mix keeps the tint's hue: fix the rgb.
    if (m_variant == Variant::Tertiary && !m_highlighted) {
        QColor tintC = FupTheme::tint(FupTheme::color(T::Accent));
        tintC.setAlphaF(tintC.alphaF() * hov);
        fill = down ? FupTheme::color(T::Fill) : tintC;
    }

    beginBody(p, body);
    if (fill.alpha() > 0) {
        p.setPen(Qt::NoPen);
        p.setBrush(fill);
        p.drawRoundedRect(body, rad, rad);
    }
    if (FupTheme::highContrast()) {
        p.setPen(QPen(FupTheme::color(T::Label), 2));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(body.adjusted(1, 1, -1, -1), rad, rad);
    }

    // Content: [icon] [text] centered.
    const QFont font = FupTheme::font(FupTheme::Role::Headline);
    const QFontMetricsF fm(font);
    const int iconSize = m_iconOnly ? 20 : 16;
    const bool hasIcon = !m_icon.isEmpty();
    const bool hasText = !m_iconOnly && !m_text.isEmpty();
    qreal textW = 0;
    QString shown = m_text;
    const qreal avail = body.width() - 2 * hPadding() - (hasIcon ? 16 + (hasText ? 6 : 0) : 0);
    if (hasText) {
        shown = fm.elidedText(m_text, Qt::ElideRight, qMax<qreal>(0, avail));
        textW = fm.horizontalAdvance(shown);
    }
    const qreal contentW = (hasIcon ? iconSize : 0) + (hasIcon && hasText ? 6 : 0) + textW;
    qreal x = body.left() + (body.width() - contentW) / 2.0;
    if (hasIcon) {
        const qreal dpr = devicePixelRatioF();
        const QPixmap pm = FupIcon::pixmap(m_icon, iconSize, fg, dpr);
        const qreal y = body.top() + (body.height() - iconSize) / 2.0;
        p.drawPixmap(QPointF(qRound(x * dpr) / dpr, qRound(y * dpr) / dpr), pm);
        x += iconSize + (hasText ? 6 : 0);
    }
    if (hasText) {
        p.setFont(font);
        p.setPen(fg);
        const qreal base = body.top() + (body.height() - fm.height()) / 2.0 + fm.ascent();
        p.drawText(QPointF(x, base), shown);
    }
    endBody(p);
    paintFocus(p, body, rad);
}
