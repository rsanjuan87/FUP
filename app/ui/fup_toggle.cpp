#include "fup_toggle.h"

#include "fup_shadow.h"

#include <QPainter>

FupToggle::FupToggle(QWidget *parent) : FupControl(parent)
{
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setScaleOnPress(false);
    m_pos = new SpringAnimation(this, springs::Default);
    m_pos->setJumpWhenReduced(false);
    m_stretch = new SpringAnimation(this, springs::Press);
    connect(m_pos, &SpringAnimation::valueChanged, this, qOverload<>(&QWidget::update));
    connect(m_stretch, &SpringAnimation::valueChanged, this, qOverload<>(&QWidget::update));
    connect(this, &FupControl::pressedChanged, this, [this](bool down) { m_stretch->animateTo(down ? 1.0 : 0.0); });
}

QSize FupToggle::sizeHint() const
{
    return QSize(38 + 2 * focusInset(), 22 + 2 * focusInset());
}

void FupToggle::setChecked(bool checked, bool animated)
{
    if (m_checked == checked && !m_pos->isRunning())
        return;
    m_checked = checked;
    if (animated)
        m_pos->animateTo(checked ? 1.0 : 0.0);
    else
        m_pos->setValue(checked ? 1.0 : 0.0);
    update();
}

void FupToggle::setSuccessStyle(bool success)
{
    m_success = success;
    update();
}

void FupToggle::activate()
{
    m_checked = !m_checked;
    m_pos->animateTo(m_checked ? 1.0 : 0.0);
    emit toggled(m_checked);
    emit clicked();
}

void FupToggle::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QRectF body = bodyRect();
    const qreal t = qBound<qreal>(0.0, m_pos->value(), 1.0);
    using T = FupTheme::Token;

    const QColor off = FupTheme::withAlpha(FupTheme::color(T::Label), 0.16 + 0.04 * hoverProgress());
    const QColor onBase = FupTheme::color(m_success ? T::Success : T::Accent);
    const QColor on = FupTheme::mix(onBase, onBase.lighter(104), hoverProgress());
    QColor track = FupTheme::mix(off, on, t);

    beginBody(p, body);
    p.setPen(Qt::NoPen);
    p.setBrush(track);
    p.drawRoundedRect(body, body.height() / 2.0, body.height() / 2.0);
    if (FupTheme::highContrast()) {
        p.setPen(QPen(FupTheme::color(T::Label), 2));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(body.adjusted(1, 1, -1, -1), body.height() / 2.0 - 1, body.height() / 2.0 - 1);
        p.setPen(Qt::NoPen);
    }

    // Thumb: 18 px, 2 px margin; widens by 4 px while pressed, anchored to the travel side.
    const qreal d = 18.0;
    const qreal grow = 4.0 * m_stretch->value();
    const qreal travel = body.width() - 4.0 - d;
    qreal x = body.left() + 2.0 + travel * t;
    qreal w = d + grow;
    x -= grow * t; // grows towards the inside
    const QRectF thumb(x, body.top() + 2.0, w, d);
    FupShadow::paint(&p, thumb, d / 2.0, FupTheme::Elevation::E1);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawRoundedRect(thumb, d / 2.0, d / 2.0);
    // Off state keeps the glyph-free thumb; on state needs no extra mark (color + position differ).
    endBody(p);
    paintFocus(p, body, body.height() / 2.0);
}
