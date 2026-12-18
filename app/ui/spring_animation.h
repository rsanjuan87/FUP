#ifndef SPRING_ANIMATION_H
#define SPRING_ANIMATION_H

#include "fup_clock.h"

#include <QColor>
#include <QObject>
#include <QPointF>
#include <QRectF>
#include <array>
#include <cmath>
#include <functional>

/// Spring parameters (docs/design_system_fup.md, section 3.2). Mass 1, stiffness (2*pi/response)^2,
/// damping coefficient 4*pi*damping/response. damping 1.0 is critical (no overshoot).
struct Spring {
    qreal damping = 1.0;
    qreal response = 0.35; // seconds, period of the undamped spring
};

namespace springs {
constexpr Spring Default{1.0, 0.35}; ///< hover, toggle, segmented, page change, rows, cards
constexpr Spring Sheet{0.8, 0.30};   ///< sheets, popups, toast: a small bounce follows the gesture
constexpr Spring Press{1.0, 0.25};   ///< coming back from a press (0.97 -> 1.0)
constexpr Spring Micro{0.6, 0.30};   ///< confirmations: success badge, icon pulse
constexpr Spring Focus{1.0, 0.12};   ///< focus ring fade (~100 ms)
}

/// True when animations must not use springs: the FupTheme reduced-motion switch.
bool fupSpringReducedMotion();

namespace spring_detail {

/// Integrates N independent channels with a semi-implicit Euler integrator in fixed sub-steps of
/// at most 1/240 s, independent of the display refresh rate. In reduced motion a 150 ms linear
/// fade replaces the spring (or a direct jump when jumpWhenReduced is set, for translations and
/// scales).
template<int N>
class Core : public FupClockClient
{
public:
    Spring spring;
    std::array<double, N> x{}, v{}, target{}, from{};
    bool running = false;
    bool jumpWhenReduced = false;
    std::function<void()> onChanged;
    std::function<void()> onFinished;

    ~Core() override { FupClock::instance()->stop(this); }

    void setValues(const std::array<double, N> &values)
    {
        halt();
        x = values;
        target = values;
        v.fill(0.0);
    }

    void halt()
    {
        if (running)
            FupClock::instance()->stop(this);
        running = false;
        linear = false;
        changedPending = finishedPending = false;
        v.fill(0.0);
        target = x;
    }

    void animateTo(const std::array<double, N> &t, const std::array<double, N> &velocity)
    {
        if (fupSpringReducedMotion()) {
            if (jumpWhenReduced) {
                const bool same = (x == t);
                halt();
                x = t;
                target = t;
                if (!same && onChanged)
                    onChanged();
                if (!same && onFinished)
                    onFinished();
                return;
            }
            from = x;
            target = t;
            v.fill(0.0);
            linear = true;
            linT = 0.0;
            if (x == t) {
                running = false;
                return;
            }
        } else {
            linear = false;
            from = x;
            target = t;
            v = velocity;
            bool atRest = true;
            for (int i = 0; i < N; ++i)
                if (x[i] != t[i] || velocity[i] != 0.0)
                    atRest = false;
            if (atRest) {
                if (running)
                    FupClock::instance()->stop(this);
                running = false;
                return;
            }
        }
        running = true;
        FupClock::instance()->start(this);
    }

    bool advance(qreal dt) override
    {
        if (!running)
            return false;
        if (linear) {
            linT += dt;
            const double f = linT >= 0.15 ? 1.0 : linT / 0.15;
            for (int i = 0; i < N; ++i)
                x[i] = from[i] + (target[i] - from[i]) * f;
            changedPending = true;
            if (f >= 1.0) {
                running = false;
                finishedPending = true;
                return false;
            }
            return true;
        }
        const double resp = spring.response > 0.01 ? spring.response : 0.01;
        const double w = 2.0 * M_PI / resp;
        const double k = w * w;
        const double c = 4.0 * M_PI * spring.damping / resp;
        const int steps = qMax(1, int(std::ceil(dt * 240.0)));
        const double h = dt / steps;
        bool rest = true;
        for (int i = 0; i < N; ++i) {
            double xi = x[i], vi = v[i];
            for (int s = 0; s < steps; ++s) {
                vi += (-k * (xi - target[i]) - c * vi) * h;
                xi += vi * h;
            }
            x[i] = xi;
            v[i] = vi;
            const double span = std::fmax(1.0, std::fabs(target[i] - from[i]));
            if (std::fabs(xi - target[i]) >= 0.001 * span || std::fabs(vi) >= 0.01)
                rest = false;
        }
        changedPending = true;
        if (rest) {
            x = target;
            v.fill(0.0);
            running = false;
            finishedPending = true;
            return false;
        }
        return true;
    }

    void emitChanges() override
    {
        const bool ch = changedPending, fin = finishedPending;
        changedPending = finishedPending = false;
        if (ch && onChanged)
            onChanged();
        if (fin && onFinished)
            onFinished();
    }

private:
    bool linear = false;
    double linT = 0.0;
    bool changedPending = false;
    bool finishedPending = false;
};

} // namespace spring_detail

/// One animated number. Always starts from the CURRENT value and velocity: asking for a new target
/// while running never restarts or jumps. Owned by a widget (its parent); UI thread only.
class SpringAnimation : public QObject
{
    Q_OBJECT
public:
    explicit SpringAnimation(QObject *parent = nullptr, Spring spring = springs::Default);

    qreal value() const { return m_core.x[0]; }
    qreal velocity() const { return m_core.v[0]; }
    qreal target() const { return m_core.target[0]; }
    bool isRunning() const { return m_core.running; }
    void setSpring(Spring s) { m_core.spring = s; }
    Spring spring() const { return m_core.spring; }
    /// In reduced motion, jump straight to the target (translations, scales) instead of fading.
    void setJumpWhenReduced(bool jump) { m_core.jumpWhenReduced = jump; }

    /// Jump: stops and sets velocity 0. Emits nothing.
    void setValue(qreal v) { m_core.setValues({v}); }
    /// Animates from the current value and velocity.
    void animateTo(qreal target) { m_core.animateTo({target}, m_core.v); }
    /// Hands over a velocity (units/s), e.g. from a drag.
    void animateTo(qreal target, qreal velocity) { m_core.animateTo({target}, {velocity}); }
    /// Stays where it is, velocity 0.
    void stop() { m_core.halt(); }

signals:
    void valueChanged(qreal value);
    void finished();

private:
    spring_detail::Core<1> m_core;
};

/// Same API for a point, a rectangle and an RGBA color (four channels).
class SpringPoint : public QObject
{
    Q_OBJECT
public:
    explicit SpringPoint(QObject *parent = nullptr, Spring spring = springs::Default);
    QPointF value() const { return {m_core.x[0], m_core.x[1]}; }
    QPointF target() const { return {m_core.target[0], m_core.target[1]}; }
    bool isRunning() const { return m_core.running; }
    void setSpring(Spring s) { m_core.spring = s; }
    void setJumpWhenReduced(bool jump) { m_core.jumpWhenReduced = jump; }
    void setValue(const QPointF &p) { m_core.setValues({p.x(), p.y()}); }
    void animateTo(const QPointF &p) { m_core.animateTo({p.x(), p.y()}, m_core.v); }
    void stop() { m_core.halt(); }
signals:
    void valueChanged(const QPointF &value);
    void finished();
private:
    spring_detail::Core<2> m_core;
};

class SpringRect : public QObject
{
    Q_OBJECT
public:
    explicit SpringRect(QObject *parent = nullptr, Spring spring = springs::Default);
    QRectF value() const { return {m_core.x[0], m_core.x[1], m_core.x[2], m_core.x[3]}; }
    QRectF target() const { return {m_core.target[0], m_core.target[1], m_core.target[2], m_core.target[3]}; }
    bool isRunning() const { return m_core.running; }
    void setSpring(Spring s) { m_core.spring = s; }
    void setJumpWhenReduced(bool jump) { m_core.jumpWhenReduced = jump; }
    void setValue(const QRectF &r) { m_core.setValues({r.x(), r.y(), r.width(), r.height()}); }
    void animateTo(const QRectF &r) { m_core.animateTo({r.x(), r.y(), r.width(), r.height()}, m_core.v); }
    void stop() { m_core.halt(); }
signals:
    void valueChanged(const QRectF &value);
    void finished();
private:
    spring_detail::Core<4> m_core;
};

class SpringColor : public QObject
{
    Q_OBJECT
public:
    explicit SpringColor(QObject *parent = nullptr, Spring spring = springs::Default);
    QColor value() const;
    QColor target() const;
    bool isRunning() const { return m_core.running; }
    void setSpring(Spring s) { m_core.spring = s; }
    void setValue(const QColor &c);
    void animateTo(const QColor &c);
    void stop() { m_core.halt(); }
signals:
    void valueChanged(const QColor &value);
    void finished();
private:
    spring_detail::Core<4> m_core;
};

#endif // SPRING_ANIMATION_H
