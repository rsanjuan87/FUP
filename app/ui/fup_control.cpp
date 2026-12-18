#include "fup_control.h"

#include <QEvent>
#include <QFocusEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>

FupControl::FupControl(QWidget *parent) : QWidget(parent)
{
    setAttribute(Qt::WA_Hover, true);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    m_hover = new SpringAnimation(this, springs::Default);
    m_scale = new SpringAnimation(this, springs::Press);
    m_scale->setValue(1.0);
    m_scale->setJumpWhenReduced(true);
    m_ring = new SpringAnimation(this, springs::Focus);
    for (SpringAnimation *a : {m_hover, m_scale, m_ring})
        connect(a, &SpringAnimation::valueChanged, this, qOverload<>(&QWidget::update));
    connect(FupTheme::instance(), &FupTheme::themeChanged, this, qOverload<>(&QWidget::update));
}

void FupControl::setFocusInset(int inset)
{
    m_inset = qMax(0, inset);
    updateGeometry();
    update();
}

QRectF FupControl::bodyRect() const
{
    return QRectF(rect()).adjusted(m_inset, m_inset, -m_inset, -m_inset);
}

bool FupControl::bodyContains(const QPointF &pos) const
{
    return bodyRect().contains(pos);
}

void FupControl::click()
{
    if (!isEnabled())
        return;
    pressDown();
    repaint();
    pressUp(true);
}

void FupControl::activate()
{
    emit clicked();
}

void FupControl::setHoverTarget(bool on)
{
    if (m_hoverTarget == on)
        return;
    m_hoverTarget = on;
    if (isEnabled())
        m_hover->animateTo(on ? 1.0 : 0.0);
}

void FupControl::pressDown()
{
    m_pressed = true;
    if (m_scaleOnPress)
        m_scale->setValue(0.97); // same frame as the event: painted by the repaint() below
    emit pressedChanged(true);
}

void FupControl::pressUp(bool fire)
{
    if (!m_pressed)
        return;
    m_pressed = false;
    m_scale->animateTo(1.0);
    update();
    emit pressedChanged(false);
    if (fire)
        activate();
}

void FupControl::beginBody(QPainter &p, const QRectF &body)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    if (!isEnabled())
        p.setOpacity(FupTheme::kDisabledOpacity);
    const qreal s = m_scale->value();
    if (s != 1.0) {
        const QPointF c = body.center();
        p.translate(c);
        p.scale(s, s);
        p.translate(-c);
    }
}

void FupControl::endBody(QPainter &p)
{
    p.restore();
}

void FupControl::paintFocus(QPainter &p, const QRectF &body, qreal radius)
{
    const qreal a = m_ring->value();
    if (a <= 0.001 || !isEnabled())
        return;
    if (m_inset >= 3) {
        FupTheme::paintFocusRing(&p, body, radius, a);
    } else {
        // No room outside: ring drawn just inside the edge.
        FupTheme::paintFocusRing(&p, body.adjusted(2.5 + 1, 2.5 + 1, -2.5 - 1, -2.5 - 1), qMax<qreal>(0, radius - 3.5), a);
    }
}

void FupControl::enterEvent(QEvent *event)
{
    QWidget::enterEvent(event);
    setHoverTarget(true);
}

void FupControl::leaveEvent(QEvent *event)
{
    QWidget::leaveEvent(event);
    setHoverTarget(false);
    if (m_pressed && !m_keyDown)
        pressUp(false);
}

void FupControl::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !isEnabled() || !bodyContains(event->localPos())) {
        event->ignore();
        return;
    }
    pressDown();
    repaint(); // immediate: press feedback never waits for the event loop
    event->accept();
}

void FupControl::mouseMoveEvent(QMouseEvent *event)
{
    if (m_pressed && !m_keyDown) {
        const bool inside = bodyContains(event->localPos());
        if (!inside)
            pressUp(false);
    }
    QWidget::mouseMoveEvent(event);
}

void FupControl::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !m_pressed || m_keyDown) {
        QWidget::mouseReleaseEvent(event);
        return;
    }
    const bool inside = bodyContains(event->localPos());
    pressUp(inside);
    event->accept();
}

void FupControl::keyPressEvent(QKeyEvent *event)
{
    if (!event->isAutoRepeat() && isEnabled()
        && (event->key() == Qt::Key_Space || event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)) {
        m_keyDown = true;
        m_ringWanted = true;
        m_ring->animateTo(1.0);
        pressDown();
        repaint();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void FupControl::keyReleaseEvent(QKeyEvent *event)
{
    if (m_keyDown && !event->isAutoRepeat()
        && (event->key() == Qt::Key_Space || event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)) {
        m_keyDown = false;
        pressUp(true);
        event->accept();
        return;
    }
    QWidget::keyReleaseEvent(event);
}

void FupControl::focusInEvent(QFocusEvent *event)
{
    QWidget::focusInEvent(event);
    const Qt::FocusReason r = event->reason();
    if (r == Qt::TabFocusReason || r == Qt::BacktabFocusReason || r == Qt::ShortcutFocusReason) {
        m_ringWanted = true;
        m_ring->animateTo(1.0);
    }
}

void FupControl::focusOutEvent(QFocusEvent *event)
{
    QWidget::focusOutEvent(event);
    m_ringWanted = false;
    m_ring->animateTo(0.0);
    if (m_pressed)
        pressUp(false);
    m_keyDown = false;
}

void FupControl::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::EnabledChange) {
        if (!isEnabled()) {
            m_hover->setValue(0.0);
            if (m_pressed)
                pressUp(false);
            m_scale->setValue(1.0);
        } else if (m_hoverTarget) {
            m_hover->animateTo(1.0);
        }
        update();
    }
}

void FupControl::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    m_hoverTarget = false;
    m_hover->setValue(0.0);
    m_scale->setValue(1.0);
    m_pressed = false;
}
