#ifndef FUP_TOGGLE_H
#define FUP_TOGGLE_H

#include "fup_control.h"

/// Switch (section 4.2): 38 x 22 pill track, 18 px white thumb. The click moves the value at once;
/// the thumb follows with a spring. Pressed: the thumb stretches by 4 px. Space toggles.
/// Accessible role CheckBox (checked state exposed).
class FupToggle : public FupControl
{
    Q_OBJECT
public:
    explicit FupToggle(QWidget *parent = nullptr);

    bool isChecked() const { return m_checked; }
    /// Sets the value without emitting toggled(); the thumb animates (or jumps if `animated` is false).
    void setChecked(bool checked, bool animated = true);
    /// On color: accent by default, success for status settings.
    void setSuccessStyle(bool success);
    void setAccessibleLabel(const QString &name) { setAccessibleName(name); }

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

signals:
    /// Emitted when the user (mouse or keyboard) changes the value.
    void toggled(bool checked);

protected:
    void paintEvent(QPaintEvent *event) override;
    void activate() override;

private:
    bool m_checked = false;
    bool m_success = false;
    SpringAnimation *m_pos;     // 0 = off, 1 = on
    SpringAnimation *m_stretch; // 0..1 while pressed
};

#endif // FUP_TOGGLE_H
