#include "spring_animation.h"

#include "fup_theme.h"

bool fupSpringReducedMotion()
{
    return FupTheme::reducedMotion();
}

SpringAnimation::SpringAnimation(QObject *parent, Spring spring) : QObject(parent)
{
    m_core.spring = spring;
    m_core.onChanged = [this]() { emit valueChanged(m_core.x[0]); };
    m_core.onFinished = [this]() { emit finished(); };
}

SpringPoint::SpringPoint(QObject *parent, Spring spring) : QObject(parent)
{
    m_core.spring = spring;
    m_core.onChanged = [this]() { emit valueChanged(value()); };
    m_core.onFinished = [this]() { emit finished(); };
}

SpringRect::SpringRect(QObject *parent, Spring spring) : QObject(parent)
{
    m_core.spring = spring;
    m_core.onChanged = [this]() { emit valueChanged(value()); };
    m_core.onFinished = [this]() { emit finished(); };
}

SpringColor::SpringColor(QObject *parent, Spring spring) : QObject(parent)
{
    m_core.spring = spring;
    m_core.onChanged = [this]() { emit valueChanged(value()); };
    m_core.onFinished = [this]() { emit finished(); };
}

static QColor colorFrom(const std::array<double, 4> &c)
{
    auto cl = [](double v) { return qBound(0.0, v, 1.0); };
    return QColor::fromRgbF(cl(c[0]), cl(c[1]), cl(c[2]), cl(c[3]));
}

static std::array<double, 4> channelsOf(const QColor &c)
{
    return {c.redF(), c.greenF(), c.blueF(), c.alphaF()};
}

QColor SpringColor::value() const { return colorFrom(m_core.x); }
QColor SpringColor::target() const { return colorFrom(m_core.target); }
void SpringColor::setValue(const QColor &c) { m_core.setValues(channelsOf(c)); }
void SpringColor::animateTo(const QColor &c) { m_core.animateTo(channelsOf(c), m_core.v); }
