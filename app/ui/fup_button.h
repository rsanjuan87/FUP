#ifndef FUP_BUTTON_H
#define FUP_BUTTON_H

#include "fup_control.h"

/// The five buttons of section 4.1. Heights: Regular 32, Compact 28, Large 44 (pill, min width
/// 140). The widget is 2 * focusInset() larger than the body (see FupControl).
class FupButton : public FupControl
{
    Q_OBJECT
public:
    enum class Variant { Primary, Secondary, Tertiary, Destructive, DestructiveConfirm };
    enum class Size { Regular, Compact, Large };

    explicit FupButton(const QString &text = QString(), Variant variant = Variant::Secondary,
                       QWidget *parent = nullptr);

    QString text() const { return m_text; }
    void setText(const QString &text);
    /// Icon name from the kit set (16 px, tinted with the label color). Empty = none.
    void setIconName(const QString &name);
    void setVariant(Variant variant);
    Variant variant() const { return m_variant; }
    void setSize(Size size);
    Size size() const { return m_size; }
    /// Square button with only an icon (28 x 28 body, radius 8, icon 20). Requires an icon name.
    void setIconOnly(bool iconOnly);
    /// Locked "pressed" look (tinted accent fill), e.g. the Home button while its window is open.
    void setHighlighted(bool highlighted);
    /// Minimum width of the body (the Large buttons use 140 by default).
    void setMinimumBodyWidth(int width);
    /// Accessible name when it differs from the visible text (icon-only buttons need one).
    void setAccessibleLabel(const QString &name);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    int bodyHeight() const;
    int hPadding() const;
    qreal radius() const;
    int contentWidth() const;
    /// Keeps the automatic tooltip (icon-only: accessible name; text: only when elided) in sync
    /// without overwriting a tooltip set explicitly with setToolTip().
    void updateAutoToolTip();

    QString m_text;
    QString m_icon;
    Variant m_variant;
    Size m_size = Size::Regular;
    bool m_iconOnly = false;
    bool m_highlighted = false;
    bool m_customA11y = false;
    QString m_autoTip;
    int m_minBodyWidth = 0;
};

#endif // FUP_BUTTON_H
