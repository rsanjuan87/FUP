#include "elided_text_label.h"
#include "popup_style.h"

#include <QEvent>
#include <QtMath>
#include <QFontMetricsF>
#include <QPainter>
#include <QTextLayout>
#include <QTextOption>

ElidedTextLabel::ElidedTextLabel(QWidget *parent) : QWidget(parent)
{
    setLayoutDirection(Qt::LayoutDirectionAuto);
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
}

void ElidedTextLabel::setText(const QString &text)
{
    const QString clean = popup_style::sanitizePlain(text, maxChars);
    if (clean == fullText)
        return;
    fullText = clean;
    refreshHeight();
    update();
}

void ElidedTextLabel::setMaxLines(int lines)
{
    maxLines = qMax(1, lines);
    refreshHeight();
    update();
}

void ElidedTextLabel::setTextWidth(int width)
{
    textWidth = width;
    setFixedWidth(width);
    refreshHeight();
}

void ElidedTextLabel::setSecondary(bool value)
{
    secondary = value;
    update();
}

QList<ElidedTextLabel::Line> ElidedTextLabel::layoutLines(int width, qreal *height) const
{
    QList<Line> out;
    qreal y = 0;
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    option.setTextDirection(Qt::LayoutDirectionAuto);

    const QFontMetricsF metrics(font());
    // Paragraphs are laid out one by one so '\n' always starts a new line.
    const QStringList paragraphs = fullText.split(QLatin1Char('\n'));
    bool truncated = false;
    for (int p = 0; p < paragraphs.size() && !truncated; ++p) {
        QTextLayout layout(paragraphs.at(p), font());
        layout.setTextOption(option);
        layout.beginLayout();
        while (true) {
            QTextLine line = layout.createLine();
            if (!line.isValid())
                break;
            line.setLineWidth(width);
            if (out.size() >= maxLines) {
                truncated = true;
                break;
            }
            Line item;
            item.text = paragraphs.at(p).mid(line.textStart(), line.textLength());
            item.pos = QPointF(0, y);
            out.append(item);
            y += metrics.height();
        }
        layout.endLayout();
        if (!truncated && p + 1 < paragraphs.size() && out.size() >= maxLines
            && !paragraphs.mid(p + 1).join(QString()).isEmpty())
            truncated = true;
    }
    if (truncated && !out.isEmpty()) {
        Line &last = out.last();
        last.text = metrics.elidedText(last.text.trimmed() + QStringLiteral(" ..."),
                                       Qt::ElideRight, width);
        // Keep the text and the marker in one piece when it fits.
        last.elided = true;
    }
    if (height != nullptr)
        *height = y;
    return out;
}

void ElidedTextLabel::refreshHeight()
{
    if (textWidth <= 0)
        return;
    qreal height = 0;
    layoutLines(textWidth, &height);
    setFixedHeight(qMax(1, qCeil(height)));
    updateGeometry();
}

QSize ElidedTextLabel::sizeHint() const
{
    const int width = textWidth > 0 ? textWidth : 240;
    qreal height = 0;
    layoutLines(width, &height);
    return QSize(width, qCeil(height));
}

QSize ElidedTextLabel::minimumSizeHint() const
{
    return QSize(32, QFontMetrics(font()).height());
}

void ElidedTextLabel::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::TextAntialiasing);
    p.setPen(secondary ? popup_style::secondaryText(palette())
                       : palette().color(QPalette::WindowText));
    p.setFont(font());
    const QFontMetricsF metrics(font());
    const QList<Line> lines = layoutLines(width(), nullptr);
    for (const Line &line : lines) {
        QTextOption option;
        option.setTextDirection(Qt::LayoutDirectionAuto);
        option.setAlignment(Qt::AlignLeft);
        option.setWrapMode(QTextOption::NoWrap);
        p.drawText(QRectF(line.pos.x(), line.pos.y(), width(), metrics.height()), line.text,
                   option);
    }
}

void ElidedTextLabel::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::FontChange)
        refreshHeight();
    if (event->type() == QEvent::PaletteChange)
        update();
}
