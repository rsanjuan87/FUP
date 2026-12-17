#ifndef FUP_PROGRESS_RING_H
#define FUP_PROGRESS_RING_H

#include "fup_theme.h"
#include "spring_animation.h"

#include <QWidget>

/// Circular progress (section 4.4). Diameters 20 (rows), 32 (lists), 64 (hero); stroke 2.5 / 3 / 4,
/// round caps, starts at the top and runs clockwise. Indeterminate: a 25 % arc turning once per
/// second (reduced motion: fixed ring that breathes 40 % to 100 % opacity). Complete: the arc
/// reaches 100 %, turns to success, a check mark draws itself in 0.35 s and the ring pulses.
/// The 64 size shows the percentage in the center in fixed-width digit cells.
class FupProgressRing : public QWidget
{
    Q_OBJECT
public:
    enum class Size { Small = 20, Medium = 32, Large = 64 };

    explicit FupProgressRing(Size size = Size::Small, QWidget *parent = nullptr);

    void setSize(Size size);
    /// 0..1.
    void setValue(qreal value, bool animated = true);
    qreal value() const { return m_target; }
    void setIndeterminate(bool indeterminate);
    bool isIndeterminate() const { return m_indeterminate; }
    /// Finishes with the success animation. setComplete(false) returns to the plain ring.
    void setComplete(bool complete);
    bool isComplete() const { return m_complete; }
    /// Percentage in the center (default: only for Size::Large).
    void setShowPercent(bool show);
    void setAccessibleLabel(const QString &name) { setAccessibleName(name); }

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    qreal diameter() const { return int(m_size); }
    qreal stroke() const;
    void updateTicker();

    Size m_size;
    SpringAnimation *m_value;
    SpringAnimation *m_check;   // 0..1 check mark drawing
    SpringAnimation *m_success; // 0..1 color to success
    SpringAnimation *m_pulse;   // scale 1 -> 1.06 -> 1
    class FupFrameTicker *m_ticker;
    qreal m_target = 0;
    qreal m_phase = 0;
    bool m_indeterminate = false;
    bool m_complete = false;
    int m_showPercent = -1; // -1 = auto
};

#endif // FUP_PROGRESS_RING_H
