#ifndef FUP_CONTROL_H
#define FUP_CONTROL_H

#include "fup_theme.h"
#include "spring_animation.h"

#include <QWidget>

/// Base of every pressable kit control (button, card, row, ...). Owns the shared interaction model
/// of section 3.4: hover fill spring, press scale 0.97 painted in the same frame as the mouse
/// press, keyboard focus ring (Tab/Backtab/Shortcut only), disabled opacity 0.4, theme repaint.
///
/// Geometry: the widget is `focusInset()` px larger than its visual body on every side (default
/// FupTheme::kFocusInset = 4) so the ring is never clipped. Pass 0 to setFocusInset() when the
/// control sits where a ring outside is impossible: the ring is then drawn inside the edge.
///
/// Subclasses draw inside paintEvent: `QRectF body = bodyRect(); beginBody(p, body); ...;
/// endBody(p); paintFocus(p, body, radius);`.
class FupControl : public QWidget
{
    Q_OBJECT
public:
    explicit FupControl(QWidget *parent = nullptr);

    int focusInset() const { return m_inset; }
    void setFocusInset(int inset);

    /// Visual rectangle (widget rect minus the focus inset), in widget coordinates.
    virtual QRectF bodyRect() const;

    /// Programmatic click: press feedback, then clicked(). Respects enabled state.
    void click();

    /// Toggle-like controls animate something else instead of scaling on press.
    void setScaleOnPress(bool on) { m_scaleOnPress = on; }

signals:
    void clicked();
    void pressedChanged(bool pressed);

protected:
    /// 0..1: how much the hover fill is shown.
    qreal hoverProgress() const { return m_hover->value(); }
    qreal pressScale() const { return m_scale->value(); }
    bool isPressedDown() const { return m_pressed; }
    /// True while the pointer is over the control.
    bool isHovered() const { return m_hoverTarget; }
    /// Called on release inside the widget (default emits clicked()).
    virtual void activate();
    /// Hit-test shape (default: the body rect).
    virtual bool bodyContains(const QPointF &pos) const;

    /// Applies disabled opacity and the press scale around the body center.
    void beginBody(QPainter &p, const QRectF &body);
    void endBody(QPainter &p);
    /// Draws the focus ring if the keyboard focus is visible. Outside beginBody/endBody.
    void paintFocus(QPainter &p, const QRectF &body, qreal radius);

    void enterEvent(QEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void changeEvent(QEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void pressDown();
    void pressUp(bool fire);
    void setHoverTarget(bool on);

    SpringAnimation *m_hover;
    SpringAnimation *m_scale;
    SpringAnimation *m_ring;
    int m_inset = FupTheme::kFocusInset;
    bool m_pressed = false;
    bool m_hoverTarget = false;
    bool m_ringWanted = false;
    bool m_keyDown = false;
    bool m_scaleOnPress = true;
};

#endif // FUP_CONTROL_H
