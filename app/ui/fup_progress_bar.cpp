#include "fup_progress_bar.h"

#include "fup_clock.h"

#include <QPainter>
#include <QtMath>

FupProgressBar::FupProgressBar(QWidget *parent) : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFixedHeight(4);
    m_value = new SpringAnimation(this, springs::Default);
    m_ticker = new FupFrameTicker(this);
    connect(m_value, &SpringAnimation::valueChanged, this, qOverload<>(&QWidget::update));
    connect(m_ticker, &FupFrameTicker::frame, this, [this](qreal dt) {
        m_phase += dt;
        update();
    });
    connect(FupTheme::instance(), &FupTheme::themeChanged, this, qOverload<>(&QWidget::update));
}

void FupProgressBar::setValue(qreal value, bool animated)
{
    m_target = qBound<qreal>(0.0, value, 1.0);
    if (animated)
        m_value->animateTo(m_target);
    else
        m_value->setValue(m_target);
    setAccessibleDescription(QStringLiteral("%1%").arg(qRound(m_target * 100)));
}

void FupProgressBar::setIndeterminate(bool indeterminate)
{
    m_indeterminate = indeterminate;
    m_phase = 0;
    updateTicker();
    update();
}

void FupProgressBar::updateTicker()
{
    if (m_indeterminate && isVisible())
        m_ticker->start();
    else
        m_ticker->stop();
}

void FupProgressBar::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    updateTicker();
}

void FupProgressBar::hideEvent(QHideEvent *e)
{
    QWidget::hideEvent(e);
    m_ticker->stop();
}

static qreal easeInOut(qreal t)
{
    return t < 0.5 ? 2 * t * t : 1 - qPow(-2 * t + 2, 2) / 2;
}

void FupProgressBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    using T = FupTheme::Token;
    const QRectF r(rect());
    const qreal rad = r.height() / 2.0;
    if (!isEnabled())
        p.setOpacity(FupTheme::kDisabledOpacity);
    p.setPen(Qt::NoPen);
    p.setBrush(FupTheme::withAlpha(FupTheme::color(T::Label), 0.10));
    p.drawRoundedRect(r, rad, rad);
    p.setBrush(FupTheme::color(T::Accent));
    if (m_indeterminate) {
        if (FupTheme::reducedMotion()) {
            const qreal ph = std::fmod(m_phase / 1.2, 1.0);
            const qreal o = 0.35 + 0.65 * (0.5 - 0.5 * qCos(ph * 2 * M_PI));
            p.setOpacity(o);
            p.drawRoundedRect(r, rad, rad);
        } else {
            const qreal ph = easeInOut(std::fmod(m_phase / 1.4, 1.0));
            const qreal cw = r.width() * 0.30;
            const qreal x = -cw + ph * (r.width() + cw);
            p.setClipRect(r);
            p.drawRoundedRect(QRectF(x, r.top(), cw, r.height()), rad, rad);
        }
        return;
    }
    const qreal v = qBound<qreal>(0.0, m_value->value(), 1.0);
    if (v > 0.0)
        p.drawRoundedRect(QRectF(r.left(), r.top(), qMax(r.height(), r.width() * v), r.height()), rad, rad);
}
