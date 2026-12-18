#include "fup_progress_ring.h"

#include "fup_clock.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>

FupProgressRing::FupProgressRing(Size size, QWidget *parent) : QWidget(parent), m_size(size)
{
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_value = new SpringAnimation(this, springs::Default);
    m_check = new SpringAnimation(this, Spring{1.0, 0.30});
    m_success = new SpringAnimation(this, Spring{1.0, 0.15});
    m_pulse = new SpringAnimation(this, springs::Micro);
    m_pulse->setValue(0.0);
    m_ticker = new FupFrameTicker(this);
    for (SpringAnimation *a : {m_value, m_check, m_success, m_pulse})
        connect(a, &SpringAnimation::valueChanged, this, qOverload<>(&QWidget::update));
    connect(m_ticker, &FupFrameTicker::frame, this, [this](qreal dt) {
        m_phase += dt;
        update();
    });
    connect(FupTheme::instance(), &FupTheme::themeChanged, this, qOverload<>(&QWidget::update));
}

qreal FupProgressRing::stroke() const
{
    switch (m_size) {
    case Size::Small: return 2.5;
    case Size::Medium: return 3.0;
    default: return 4.0;
    }
}

QSize FupProgressRing::sizeHint() const
{
    // A little extra room for the pulse scale.
    const int pad = m_size == Size::Large ? 4 : 2;
    return QSize(int(m_size) + 2 * pad, int(m_size) + 2 * pad);
}

void FupProgressRing::setSize(Size size)
{
    m_size = size;
    updateGeometry();
    update();
}

void FupProgressRing::setValue(qreal value, bool animated)
{
    m_target = qBound<qreal>(0.0, value, 1.0);
    if (animated)
        m_value->animateTo(m_target);
    else
        m_value->setValue(m_target);
    setAccessibleDescription(QStringLiteral("%1%").arg(qRound(m_target * 100)));
}

void FupProgressRing::setIndeterminate(bool indeterminate)
{
    m_indeterminate = indeterminate;
    m_phase = 0;
    updateTicker();
    update();
}

void FupProgressRing::setShowPercent(bool show)
{
    m_showPercent = show ? 1 : 0;
    update();
}

void FupProgressRing::setComplete(bool complete)
{
    if (m_complete == complete)
        return;
    m_complete = complete;
    if (complete) {
        m_indeterminate = false;
        updateTicker();
        m_value->animateTo(1.0);
        m_success->animateTo(1.0);
        m_check->setValue(0.0);
        m_check->animateTo(1.0);
        m_pulse->setValue(0.0);
        m_pulse->animateTo(0.0);
        // Pulse: kick up and let the micro spring (damping 0.6) settle back to 0.
        m_pulse->animateTo(0.0, 40.0);
    } else {
        m_success->setValue(0.0);
        m_check->setValue(0.0);
        m_pulse->setValue(0.0);
    }
    update();
}

void FupProgressRing::updateTicker()
{
    if (m_indeterminate && isVisible())
        m_ticker->start();
    else
        m_ticker->stop();
}

void FupProgressRing::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    updateTicker();
}

void FupProgressRing::hideEvent(QHideEvent *e)
{
    QWidget::hideEvent(e);
    m_ticker->stop();
}

void FupProgressRing::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    using T = FupTheme::Token;
    if (!isEnabled())
        p.setOpacity(FupTheme::kDisabledOpacity);

    const qreal d = diameter();
    const qreal sw = stroke();
    const qreal scale = 1.0 + 0.06 * qBound<qreal>(-1.0, m_pulse->value(), 1.5);
    p.translate(rect().center() + QPointF(0.5, 0.5) - QPointF(0.5, 0.5));
    p.scale(scale, scale);
    const QRectF ring(-d / 2.0 + sw / 2.0, -d / 2.0 + sw / 2.0, d - sw, d - sw);

    // Track.
    QPen track(FupTheme::withAlpha(FupTheme::color(T::Label), 0.10), sw);
    p.setPen(track);
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(ring);

    const qreal s = qBound<qreal>(0.0, m_success->value(), 1.0);
    const QColor accent = FupTheme::color(T::Accent);
    const QColor arcColor = FupTheme::mix(accent, FupTheme::color(T::Success), s);
    QPen arc(arcColor, sw);
    arc.setCapStyle(Qt::RoundCap);
    p.setPen(arc);

    if (m_indeterminate) {
        if (FupTheme::reducedMotion()) {
            const qreal ph = std::fmod(m_phase / 2.0, 1.0);
            p.setOpacity(p.opacity() * (0.4 + 0.6 * (0.5 - 0.5 * qCos(ph * 2 * M_PI))));
            p.drawEllipse(ring);
        } else {
            const qreal start = 90.0 - std::fmod(m_phase, 1.0) * 360.0; // clockwise from the top
            p.drawArc(ring, int(start * 16), int(-0.25 * 360.0 * 16));
        }
        return;
    }

    const qreal v = qBound<qreal>(0.0, m_value->value(), 1.0);
    if (v > 0.0)
        p.drawArc(ring, 90 * 16, int(-v * 360.0 * 16));

    if (m_complete && m_check->value() > 0.0) {
        // Check mark inside the ring, revealed with a dash pattern.
        const qreal k = d * 0.5;
        QPainterPath path;
        path.moveTo(-k * 0.30, 0.0);
        path.lineTo(-k * 0.06, k * 0.26);
        path.lineTo(k * 0.34, -k * 0.24);
        const qreal total = path.length();
        QPen cp(arcColor, qMax<qreal>(2.0, sw * 0.8));
        cp.setCapStyle(Qt::RoundCap);
        cp.setJoinStyle(Qt::RoundJoin);
        const qreal drawn = total * qBound<qreal>(0.0, m_check->value(), 1.0);
        cp.setDashPattern({qMax<qreal>(0.01, drawn / cp.widthF()), 1000.0});
        p.setPen(cp);
        p.drawPath(path);
        return;
    }

    const bool pct = m_showPercent < 0 ? m_size == Size::Large : m_showPercent == 1;
    if (pct) {
        QFont f = FupTheme::font(FupTheme::Role::Headline);
        f.setPointSizeF(f.pointSizeF() * 1.1);
        const QFontMetricsF fm(f);
        p.setFont(f);
        p.setPen(FupTheme::color(T::Label));
        const QString txt = QString::number(qRound(v * 100)) + QLatin1Char('%');
        // Fixed-width digit cells: the number does not jitter while counting.
        qreal cell = 0;
        for (QChar c : QStringLiteral("0123456789"))
            cell = qMax(cell, fm.horizontalAdvance(c));
        const qreal pw = fm.horizontalAdvance(QLatin1Char('%'));
        const int digits = txt.size() - 1;
        const qreal total = digits * cell + pw;
        qreal x = -total / 2.0;
        const qreal base = -fm.height() / 2.0 + fm.ascent();
        for (int i = 0; i < digits; ++i) {
            const qreal adv = fm.horizontalAdvance(txt.at(i));
            p.drawText(QPointF(x + (cell - adv) / 2.0, base), QString(txt.at(i)));
            x += cell;
        }
        p.drawText(QPointF(x, base), QStringLiteral("%"));
    }
}
