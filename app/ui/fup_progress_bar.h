#ifndef FUP_PROGRESS_BAR_H
#define FUP_PROGRESS_BAR_H

#include "fup_theme.h"
#include "spring_animation.h"

#include <QWidget>

/// Linear progress (section 4.4): 4 px tall, radius 2, track label 10 %, fill accent. The value
/// changes with a spring (never jumps). Indeterminate: a 30 % capsule sweeps left to right in
/// 1.4 s with ease in/out; in reduced motion the whole bar breathes between 35 % and 100 % opacity.
/// The animation only runs while the widget is visible and indeterminate.
class FupProgressBar : public QWidget
{
    Q_OBJECT
public:
    explicit FupProgressBar(QWidget *parent = nullptr);

    /// 0..1.
    void setValue(qreal value, bool animated = true);
    qreal value() const { return m_target; }
    void setIndeterminate(bool indeterminate);
    bool isIndeterminate() const { return m_indeterminate; }
    void setAccessibleLabel(const QString &name) { setAccessibleName(name); }

    QSize sizeHint() const override { return QSize(160, 4); }
    QSize minimumSizeHint() const override { return QSize(20, 4); }

protected:
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void updateTicker();

    SpringAnimation *m_value;
    class FupFrameTicker *m_ticker;
    qreal m_target = 0;
    qreal m_phase = 0; // seconds
    bool m_indeterminate = false;
};

#endif // FUP_PROGRESS_BAR_H
