#ifndef ELIDED_TEXT_LABEL_H
#define ELIDED_TEXT_LABEL_H

#include <QWidget>

/// Plain-text label with word wrap, a line limit and an ellipsis on the last line. Never
/// interprets HTML or links: the text comes from the phone.
class ElidedTextLabel : public QWidget
{
    Q_OBJECT
public:
    explicit ElidedTextLabel(QWidget *parent = nullptr);

    /// Control characters are removed (except '\n') and the text is cut to maxChars.
    void setText(const QString &text);
    QString text() const { return fullText; }
    void setMaxLines(int lines);
    void setMaxChars(int chars) { maxChars = chars; }
    /// Fixes the width and derives the height from the text.
    void setTextWidth(int width);
    void setSecondary(bool secondary);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    struct Line {
        QString text;
        QPointF pos;
        bool elided = false;
    };
    QList<Line> layoutLines(int width, qreal *height) const;
    void refreshHeight();

    QString fullText;
    int maxLines = 4;
    int maxChars = 1000;
    int textWidth = 0;
    bool secondary = false;
};

#endif // ELIDED_TEXT_LABEL_H
