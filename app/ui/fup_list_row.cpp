#include "fup_list_row.h"

#include "fup_icon.h"

#include <QEvent>
#include <QFontMetricsF>
#include <QPainter>
#include <QtMath>

FupListRow::FupListRow(const QString &text, const QString &iconName, QWidget *parent)
    : FupControl(parent), m_text(text), m_icon(iconName)
{
    setFocusInset(0);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setAccessibleName(text);
    m_select = new SpringAnimation(this, springs::Default);
    connect(m_select, &SpringAnimation::valueChanged, this, qOverload<>(&QWidget::update));
}

void FupListRow::setText(const QString &text)
{
    m_text = text;
    setAccessibleName(text);
    updateGeometry();
    update();
}

void FupListRow::setIconName(const QString &name)
{
    m_icon = name;
    updateGeometry();
    update();
}

void FupListRow::setTrailing(Trailing trailing)
{
    m_trailing = trailing;
    update();
}

void FupListRow::setTrailingText(const QString &text)
{
    m_trailingText = text;
    update();
}

void FupListRow::setSelected(bool selected)
{
    if (m_selected == selected)
        return;
    m_selected = selected;
    m_select->animateTo(selected ? 1.0 : 0.0);
    update();
}

void FupListRow::setTall(bool tall)
{
    m_tall = tall;
    updateGeometry();
    update();
}

void FupListRow::setHeadline(bool headline)
{
    m_headline = headline;
    updateGeometry();
    update();
}

void FupListRow::setOnMaterial(bool onMaterial)
{
    m_onMaterial = onMaterial;
    update();
}

QRectF FupListRow::bodyRect() const
{
    return QRectF(rect()).adjusted(8, m_tall ? 0 : 2, -8, m_tall ? 0 : -2);
}

QSize FupListRow::sizeHint() const
{
    const QFontMetricsF fm(FupTheme::font(m_headline ? FupTheme::Role::Headline : FupTheme::Role::Body));
    int w = 16 + qCeil(fm.horizontalAdvance(m_text)) + 16;
    if (!m_icon.isEmpty())
        w += 20 + 8;
    return QSize(w + 16, m_tall ? 44 : 32);
}

QSize FupListRow::minimumSizeHint() const
{
    return QSize(60, m_tall ? 44 : 32);
}

void FupListRow::changeEvent(QEvent *event)
{
    FupControl::changeEvent(event);
    if (event->type() == QEvent::ActivationChange)
        update();
}

void FupListRow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QRectF body = bodyRect();
    const qreal rad = 8;
    using T = FupTheme::Token;
    const bool active = window() && window()->isActiveWindow();
    const qreal sel = qBound<qreal>(0.0, m_select->value(), 1.0);

    // Fill: hover fill, blended into the selection fill.
    QColor hov = FupTheme::color(T::Fill);
    hov.setAlphaF(hov.alphaF() * hoverProgress() * (1.0 - sel));
    QColor selFill = active ? FupTheme::color(T::Accent) : FupTheme::withAlpha(FupTheme::color(T::Label), 0.12);
    selFill.setAlphaF(selFill.alphaF() * sel);
    QColor fg = FupTheme::color(T::Label);
    QColor sub = m_onMaterial ? FupTheme::withAlpha(FupTheme::color(T::Label), 0.7) : FupTheme::color(T::SecondaryLabel);
    if (m_selected && active) {
        const QColor on = FupTheme::onColor(FupTheme::color(T::Accent));
        fg = FupTheme::mix(fg, on, sel);
        sub = FupTheme::mix(sub, FupTheme::withAlpha(on, 0.8), sel);
    }

    beginBody(p, body);
    p.setPen(Qt::NoPen);
    if (isPressedDown())
        p.setBrush(m_selected ? selFill : FupTheme::color(T::FillPressed));
    else
        p.setBrush(hov);
    if (hov.alpha() > 0 || isPressedDown())
        p.drawRoundedRect(body, rad, rad);
    if (selFill.alpha() > 0) {
        p.setBrush(selFill);
        p.drawRoundedRect(body, rad, rad);
    }

    const qreal dpr = devicePixelRatioF();
    qreal x = body.left() + 8;
    if (!m_icon.isEmpty()) {
        const QPixmap pm = FupIcon::pixmap(m_icon, 20, (m_selected && active) ? fg : (m_onMaterial ? fg : FupTheme::color(T::AccentText)), dpr);
        p.drawPixmap(QPointF(qRound(x * dpr) / dpr, qRound((body.top() + (body.height() - 20) / 2.0) * dpr) / dpr), pm);
        x += 20 + 8;
    }
    qreal right = body.right() - 8;
    if (m_trailing == Trailing::Chevron) {
        const QPixmap ch = FupIcon::pixmap(QStringLiteral("chevron-right"), 12, sub, dpr);
        p.drawPixmap(QPointF(right - 12, body.top() + (body.height() - 12) / 2.0), ch);
        right -= 12 + 6;
    }
    if (!m_trailingText.isEmpty()) {
        const QFont cf = FupTheme::font(FupTheme::Role::Callout, m_onMaterial);
        const QFontMetricsF cm(cf);
        p.setFont(cf);
        p.setPen(sub);
        const qreal w = cm.horizontalAdvance(m_trailingText);
        p.drawText(QPointF(right - w, body.top() + (body.height() - cm.height()) / 2.0 + cm.ascent()), m_trailingText);
        right -= w + 8;
    }
    const QFont font = FupTheme::font(m_headline ? FupTheme::Role::Headline : FupTheme::Role::Body, m_onMaterial);
    const QFontMetricsF fm(font);
    p.setFont(font);
    p.setPen(fg);
    const QString shown = fm.elidedText(m_text, Qt::ElideRight, qMax<qreal>(0, right - x));
    p.drawText(QPointF(x, body.top() + (body.height() - fm.height()) / 2.0 + fm.ascent()), shown);
    endBody(p);
    paintFocus(p, body, rad);
}
