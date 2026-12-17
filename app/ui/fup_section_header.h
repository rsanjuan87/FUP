#ifndef FUP_SECTION_HEADER_H
#define FUP_SECTION_HEADER_H

#include "fup_theme.h"

#include <QWidget>

/// Section header (section 4.3): callout semibold in secondaryLabel, 24 px above, 8 px below, no
/// capitals, no rule. Optional footer note (caption, secondaryLabel) is a separate FupLabel.
class FupSectionHeader : public QWidget
{
    Q_OBJECT
public:
    explicit FupSectionHeader(const QString &text = QString(), QWidget *parent = nullptr);

    QString text() const { return m_text; }
    void setText(const QString &text);
    /// Drops the 24 px top space (first header of a view).
    void setFirst(bool first);
    /// Left indent of the text (default 16: aligns with the content of grouped cards).
    void setIndent(int indent);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QFont headerFont() const;

    QString m_text;
    bool m_first = false;
    int m_indent = 16;
};

#endif // FUP_SECTION_HEADER_H
