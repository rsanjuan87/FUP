#ifndef FUP_LIST_ROW_H
#define FUP_LIST_ROW_H

#include "fup_control.h"

/// Sidebar / list row (section 4.3): 32 px tall (Tall: 44 for forms), 8 px side margin, radius 8.
/// Transparent at rest, `fill` on hover, accent fill with on-accent text when selected (grey
/// `label` 12 % fill while the window is inactive), 0.97 scale on press. Icon 20 on the left,
/// optional trailing badge text or chevron. The keyboard ring is drawn inside the row (the row
/// has no room outside): focusInset is 0.
class FupListRow : public FupControl
{
    Q_OBJECT
public:
    enum class Trailing { None, Chevron };

    explicit FupListRow(const QString &text = QString(), const QString &iconName = QString(),
                        QWidget *parent = nullptr);

    QString text() const { return m_text; }
    void setText(const QString &text);
    void setIconName(const QString &name);
    void setTrailing(Trailing trailing);
    /// Small secondary text at the right (a count, a value). Empty = none.
    void setTrailingText(const QString &text);
    void setSelected(bool selected);
    bool isSelected() const { return m_selected; }
    /// 44 px form row instead of the 32 px sidebar row.
    void setTall(bool tall);
    /// Body text uses the Headline role when true (default), Body otherwise.
    void setHeadline(bool headline);
    /// Row on a translucent material: secondary text becomes label at 70 %.
    void setOnMaterial(bool onMaterial);

    QRectF bodyRect() const override;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    QString m_text;
    QString m_icon;
    QString m_trailingText;
    Trailing m_trailing = Trailing::None;
    bool m_selected = false;
    bool m_tall = false;
    bool m_headline = true;
    bool m_onMaterial = false;
    SpringAnimation *m_select;
};

#endif // FUP_LIST_ROW_H
