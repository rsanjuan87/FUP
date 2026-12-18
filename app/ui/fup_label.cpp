#include "fup_label.h"

#include <QEvent>
#include <QFontMetricsF>
#include <QPainter>
#include <QTextLayout>
#include <QTextOption>
#include <QtMath>

FupLabel::FupLabel(const QString &text, FupTheme::Role role, QWidget *parent)
    : QWidget(parent), m_text(text), m_role(role)
{
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    connect(FupTheme::instance(), &FupTheme::themeChanged, this, [this]() { updateGeometry(); update(); });
}

void FupLabel::setText(const QString &text)
{
    if (text == m_text)
        return;
    m_text = text;
    updateGeometry();
    update();
}

void FupLabel::setRole(FupTheme::Role role)
{
    m_role = role;
    updateGeometry();
    update();
}

void FupLabel::setToken(FupTheme::Token token)
{
    m_token = token;
    m_useColor = false;
    update();
}

void FupLabel::setColor(const QColor &color)
{
    m_color = color;
    m_useColor = true;
    update();
}

void FupLabel::setAlignment(Qt::Alignment alignment)
{
    m_alignment = alignment;
    update();
}

void FupLabel::setWordWrap(bool wrap)
{
    m_wrap = wrap;
    setSizePolicy(QSizePolicy::Preferred, wrap ? QSizePolicy::MinimumExpanding : QSizePolicy::Fixed);
    updateGeometry();
    update();
}

void FupLabel::setMaxLines(int lines)
{
    m_maxLines = qMax(0, lines);
    updateGeometry();
    update();
}

void FupLabel::setOnMaterial(bool onMaterial)
{
    m_onMaterial = onMaterial;
    updateGeometry();
    update();
}

QFont FupLabel::currentFont() const
{
    return FupTheme::font(m_role, m_onMaterial);
}

QColor FupLabel::currentColor() const
{
    return m_useColor ? m_color : FupTheme::color(m_token);
}

FupLabel::Layout FupLabel::layoutFor(int width) const
{
    Layout out;
    const QFont f = currentFont();
    const qreal px = FupTheme::pixelSize(m_role);
    out.lineHeight = qCeil(px * FupTheme::lineHeightFactor(m_role));
    const QFontMetricsF fm(f);
    if (m_text.isEmpty())
        return out;
    if (!m_wrap) {
        out.lines.append(m_text.contains(QLatin1Char('\n')) ? m_text.section(QLatin1Char('\n'), 0, 0) : m_text);
        out.textWidth = fm.horizontalAdvance(out.lines.first());
        return out;
    }
    QTextLayout layout(m_text, f);
    QTextOption opt;
    opt.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(opt);
    layout.beginLayout();
    while (true) {
        QTextLine line = layout.createLine();
        if (!line.isValid())
            break;
        line.setLineWidth(qMax(1, width));
        out.lines.append(m_text.mid(line.textStart(), line.textLength()).trimmed());
        out.textWidth = qMax(out.textWidth, line.naturalTextWidth());
    }
    layout.endLayout();
    if (m_maxLines > 0 && out.lines.size() > m_maxLines) {
        // Rebuild the last kept line with the rest appended so the elision covers it.
        QStringList kept;
        for (int i = 0; i < m_maxLines - 1; ++i)
            kept << out.lines.at(i);
        QString rest;
        for (int i = m_maxLines - 1; i < out.lines.size(); ++i)
            rest += (rest.isEmpty() ? QString() : QStringLiteral(" ")) + out.lines.at(i);
        kept << fm.elidedText(rest, Qt::ElideRight, width);
        out.lines = QVector<QString>(kept.begin(), kept.end());
    }
    return out;
}

int FupLabel::heightForWidth(int width) const
{
    const Layout l = layoutFor(width);
    return qMax(1, int(l.lines.size() * l.lineHeight));
}

QSize FupLabel::sizeHint() const
{
    if (!m_wrap) {
        const Layout l = layoutFor(100000);
        return QSize(qCeil(l.textWidth) + 1, qMax(1, int(l.lineHeight)));
    }
    const int w = width() > 0 ? width() : 280;
    const Layout l = layoutFor(w);
    return QSize(qMin(w, qCeil(l.textWidth) + 1), qMax(1, int(l.lines.size() * l.lineHeight)));
}

QSize FupLabel::minimumSizeHint() const
{
    if (m_wrap)
        return QSize(40, int(layoutFor(100000).lineHeight));
    return QSize(0, int(layoutFor(100000).lineHeight));
}

void FupLabel::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::FontChange || event->type() == QEvent::EnabledChange)
        update();
}

void FupLabel::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    const Layout l = layoutFor(width());
    if (l.lines.isEmpty())
        return;
    const QFont f = currentFont();
    p.setFont(f);
    QColor c = currentColor();
    if (!isEnabled())
        c.setAlphaF(c.alphaF() * FupTheme::kDisabledOpacity);
    p.setPen(c);
    const QFontMetricsF fm(f);
    const qreal total = l.lines.size() * l.lineHeight;
    qreal y = 0;
    if (m_alignment & Qt::AlignVCenter)
        y = (height() - total) / 2.0;
    else if (m_alignment & Qt::AlignBottom)
        y = height() - total;
    for (const QString &raw : l.lines) {
        QString s = raw;
        if (!m_wrap && fm.horizontalAdvance(s) > width())
            s = fm.elidedText(s, Qt::ElideRight, width());
        const qreal baseline = y + (l.lineHeight - fm.height()) / 2.0 + fm.ascent();
        qreal x = 0;
        const qreal sw = fm.horizontalAdvance(s);
        if (m_alignment & Qt::AlignHCenter)
            x = (width() - sw) / 2.0;
        else if (m_alignment & Qt::AlignRight)
            x = width() - sw;
        p.drawText(QPointF(x, baseline), s);
        y += l.lineHeight;
    }
}
