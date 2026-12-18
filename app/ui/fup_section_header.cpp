#include "fup_section_header.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QtMath>

FupSectionHeader::FupSectionHeader(const QString &text, QWidget *parent) : QWidget(parent), m_text(text)
{
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    setAccessibleName(text);
    connect(FupTheme::instance(), &FupTheme::themeChanged, this, [this]() { updateGeometry(); update(); });
}

void FupSectionHeader::setText(const QString &text)
{
    m_text = text;
    setAccessibleName(text);
    updateGeometry();
    update();
}

void FupSectionHeader::setFirst(bool first)
{
    m_first = first;
    updateGeometry();
    update();
}

void FupSectionHeader::setIndent(int indent)
{
    m_indent = indent;
    update();
}

QFont FupSectionHeader::headerFont() const
{
    QFont f = FupTheme::font(FupTheme::Role::Callout);
    f.setWeight(QFont::DemiBold);
    return f;
}

QSize FupSectionHeader::sizeHint() const
{
    const qreal lh = qCeil(FupTheme::pixelSize(FupTheme::Role::Callout) * FupTheme::lineHeightFactor(FupTheme::Role::Callout));
    const QFontMetricsF fm(headerFont());
    return QSize(m_indent + qCeil(fm.horizontalAdvance(m_text)), int(lh) + 8 + (m_first ? 0 : 24));
}

void FupSectionHeader::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    const QFont f = headerFont();
    const QFontMetricsF fm(f);
    p.setFont(f);
    p.setPen(FupTheme::color(FupTheme::Token::SecondaryLabel));
    const qreal lh = qCeil(FupTheme::pixelSize(FupTheme::Role::Callout) * FupTheme::lineHeightFactor(FupTheme::Role::Callout));
    const qreal top = m_first ? 0 : 24;
    const QString shown = fm.elidedText(m_text, Qt::ElideRight, width() - m_indent);
    p.drawText(QPointF(m_indent, top + (lh - fm.height()) / 2.0 + fm.ascent()), shown);
}
