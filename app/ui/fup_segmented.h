#ifndef FUP_SEGMENTED_H
#define FUP_SEGMENTED_H

#include "fup_control.h"

#include <QVector>

/// Segmented control (section 4.2): 28 px track (radius 8), thumb (radius 6) that travels with a
/// spring under the selected segment. Up to 4 segments; each has text, an icon, or both (icon only
/// segments need an accessible label). Left/Right arrows change the selection; Tab enters/leaves.
class FupSegmented : public FupControl
{
    Q_OBJECT
public:
    struct Segment {
        QString text;
        QString iconName;      ///< kit icon (16 px) shown before the text
        QString accessibleName; ///< needed for icon-only segments
    };

    explicit FupSegmented(QWidget *parent = nullptr);

    void setSegments(const QVector<Segment> &segments);
    int count() const { return m_segments.size(); }
    int currentIndex() const { return m_current; }
    /// Selects without emitting; animates unless `animated` is false.
    void setCurrentIndex(int index, bool animated = true);
    void setAccessibleLabel(const QString &name) { setAccessibleName(name); }

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

signals:
    /// Emitted when the user changes the selection.
    void currentIndexChanged(int index);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void activate() override;

private:
    int segmentAt(const QPointF &pos) const;
    qreal segmentWidth() const;
    void select(int index);

    QVector<Segment> m_segments;
    int m_current = 0;
    int m_pressIndex = -1;
    int m_hoverIndex = -1;
    SpringAnimation *m_thumb;
};

#endif // FUP_SEGMENTED_H
