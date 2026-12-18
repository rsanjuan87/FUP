#include "fup_clock.h"

#include <QGuiApplication>
#include <QScreen>
#include <QtMath>

FupClock::FupClock(QObject *parent) : QObject(parent)
{
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &FupClock::onTimeout);
}

FupClock *FupClock::instance()
{
    static FupClock *self = new FupClock(qApp);
    return self;
}

void FupClock::updateInterval()
{
    qreal hz = 60.0;
    if (QScreen *s = QGuiApplication::primaryScreen())
        hz = s->refreshRate() > 20.0 ? s->refreshRate() : 60.0;
    m_timer.setInterval(qMax(1, qRound(1000.0 / hz)));
}

void FupClock::setManual(bool manual)
{
    m_manual = manual;
    if (m_manual)
        m_timer.stop();
    else if (!m_clients.isEmpty() && !m_timer.isActive())
        start(nullptr);
}

void FupClock::start(FupClockClient *client)
{
    if (client && !m_clients.contains(client))
        m_clients.append(client);
    if (m_manual || m_clients.isEmpty() || m_timer.isActive())
        return;
    updateInterval();
    m_elapsed.restart();
    m_timer.start();
}

void FupClock::stop(FupClockClient *client)
{
    m_clients.removeAll(client);
    m_pending.removeAll(client);
    if (m_clients.isEmpty())
        m_timer.stop();
}

void FupClock::onTimeout()
{
    const qreal dt = qMin<qreal>(m_elapsed.restart() / 1000.0, 1.0 / 30.0);
    advance(dt);
}

void FupClock::advance(qreal dt)
{
    if (m_inAdvance)
        return;
    m_inAdvance = true;
    const QVector<FupClockClient *> snapshot = m_clients;
    QVector<FupClockClient *> finished;
    for (FupClockClient *c : snapshot) {
        if (!m_clients.contains(c))
            continue;
        if (!c->advance(dt))
            finished.append(c);
    }
    // Finished clients leave the list first so a slot may restart them from emitChanges().
    for (FupClockClient *c : finished)
        m_clients.removeAll(c);
    m_pending = finished;
    for (FupClockClient *c : snapshot) {
        // stop() (called by a destroyed client) removes it from both lists.
        if (m_clients.contains(c) || m_pending.contains(c))
            c->emitChanges();
    }
    m_pending.clear();
    m_inAdvance = false;
    if (m_clients.isEmpty())
        m_timer.stop();
}
