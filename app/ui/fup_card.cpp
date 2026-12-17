#include "fup_card.h"

#include "fup_shadow.h"

#include <QLayoutItem>
#include <QtMath>
#include <QPainter>
#include <QVBoxLayout>

FupCard::FupCard(QWidget *parent) : FupControl(parent)
{
    setFocusPolicy(Qt::NoFocus);
    m_layout = new QVBoxLayout(this);
    m_layout->setSpacing(8);
    applyMargins();
}

void FupCard::applyMargins()
{
    const int pad = m_grouped ? 0 : m_padding;
    const int i = focusInset();
    m_layout->setContentsMargins(i + pad, i + pad, i + pad, i + pad);
    m_layout->setSpacing(m_grouped ? 0 : 8);
}

void FupCard::addWidget(QWidget *widget)
{
    m_layout->addWidget(widget);
}

void FupCard::addRow(QWidget *row)
{
    row->setMinimumHeight(qMax(row->minimumHeight(), 44));
    m_layout->addWidget(row);
}

void FupCard::setClickable(bool clickable)
{
    m_clickable = clickable;
    setFocusPolicy(clickable ? Qt::StrongFocus : Qt::NoFocus);
    setScaleOnPress(clickable);
    update();
}

void FupCard::setGrouped(bool grouped)
{
    m_grouped = grouped;
    applyMargins();
    update();
}

void FupCard::setPadding(int padding)
{
    m_padding = padding;
    applyMargins();
}

void FupCard::setElevation(FupTheme::Elevation level)
{
    m_elevation = level;
    update();
}

bool FupCard::bodyContains(const QPointF &pos) const
{
    return m_clickable && FupControl::bodyContains(pos);
}

void FupCard::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QRectF body = bodyRect();
    const qreal rad = 14;
    using T = FupTheme::Token;

    beginBody(p, body);
    if (!m_grouped && !FupTheme::highContrast())
        FupShadow::paint(&p, body, rad, m_elevation);
    p.setPen(Qt::NoPen);
    p.setBrush(FupTheme::color(T::SecondaryBackground));
    p.drawRoundedRect(body, rad, rad);
    if (m_clickable && hoverProgress() > 0.001) {
        QColor over = FupTheme::color(T::Label);
        over.setAlphaF((isPressedDown() ? 0.10 : 0.06) * (isPressedDown() ? 1.0 : hoverProgress()));
        p.setBrush(over);
        p.drawRoundedRect(body, rad, rad);
    }
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(FupTheme::highContrast() ? FupTheme::color(T::Label) : FupTheme::color(T::Separator),
                  FupTheme::highContrast() ? 2.0 : 1.0));
    p.drawRoundedRect(body.adjusted(0.5, 0.5, -0.5, -0.5), rad - 0.5, rad - 0.5);
    if (!m_grouped)
        FupShadow::paintRim(&p, body, rad);

    if (m_grouped) {
        p.setPen(QPen(FupTheme::color(T::Separator), 1.0));
        QLayoutItem *prev = nullptr;
        for (int i = 0; i < m_layout->count(); ++i) {
            QLayoutItem *item = m_layout->itemAt(i);
            if (!item->widget() || item->widget()->isHidden())
                continue;
            if (prev) {
                const qreal y = qFloor(item->geometry().top()) + 0.5;
                p.drawLine(QPointF(body.left() + 16, y), QPointF(body.right(), y));
            }
            prev = item;
        }
    }
    endBody(p);
    if (m_clickable)
        paintFocus(p, body, rad);
}
