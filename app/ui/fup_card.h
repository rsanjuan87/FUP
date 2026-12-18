#ifndef FUP_CARD_H
#define FUP_CARD_H

#include "fup_control.h"

class QVBoxLayout;

/// Card (section 4.3): secondaryBackground, radius 14, hairline border, shadow e1, inner padding 16.
///  - plain: container for any content, add widgets with addWidget() or use layout().
///  - clickable: hover fill, press scale 0.97, focus ring, clicked() signal.
///  - grouped (form group): rows of 44 separated by hairlines indented 16, no shadow, no padding;
///    add rows with addRow().
/// The widget is larger than the visible card by focusInset() on each side.
class FupCard : public FupControl
{
    Q_OBJECT
public:
    explicit FupCard(QWidget *parent = nullptr);

    QVBoxLayout *contentLayout() const { return m_layout; }
    void addWidget(QWidget *widget);
    /// Grouped mode row: minimum height 44.
    void addRow(QWidget *row);

    void setClickable(bool clickable);
    bool isClickable() const { return m_clickable; }
    void setGrouped(bool grouped);
    bool isGrouped() const { return m_grouped; }
    /// Inner padding of a plain card (default 16).
    void setPadding(int padding);
    void setElevation(FupTheme::Elevation level);
    /// Accessible name for a clickable card.
    void setAccessibleLabel(const QString &name) { setAccessibleName(name); }

protected:
    void paintEvent(QPaintEvent *event) override;
    bool bodyContains(const QPointF &pos) const override;

private:
    void applyMargins();

    QVBoxLayout *m_layout;
    bool m_clickable = false;
    bool m_grouped = false;
    int m_padding = 16;
    FupTheme::Elevation m_elevation = FupTheme::Elevation::E1;
};

#endif // FUP_CARD_H
