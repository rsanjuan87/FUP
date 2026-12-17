#ifndef FUP_CLOCK_H
#define FUP_CLOCK_H

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <QVector>

/// Something the shared clock steps every frame (springs).
class FupClockClient
{
public:
    virtual ~FupClockClient() = default;
    /// Integrates `dt` seconds. Returns true while the client still needs frames.
    virtual bool advance(qreal dt) = 0;
    /// Called after every client has advanced in the same frame: emit signals here.
    virtual void emitChanges() = 0;
};

/// One precise timer at the screen refresh rate, running only while some client is active (zero
/// active springs = timer stopped, no idle wake-ups). UI thread only.
class FupClock : public QObject
{
    Q_OBJECT
public:
    static FupClock *instance();

    void start(FupClockClient *client);
    void stop(FupClockClient *client);

    /// Steps all clients by `dt` seconds right now (what the timer does each frame; also the
    /// deterministic entry point for tests). `dt` is clamped to 1/30 s only on the timer path.
    void advance(qreal dt);

    bool isActive() const { return m_timer.isActive(); }
    int clientCount() const { return m_clients.size(); }
    /// When true the timer never runs and only advance() moves springs (tests).
    void setManual(bool manual);

private slots:
    void onTimeout();

private:
    explicit FupClock(QObject *parent = nullptr);
    void updateInterval();

    QTimer m_timer;
    QElapsedTimer m_elapsed;
    QVector<FupClockClient *> m_clients;
    QVector<FupClockClient *> m_pending; // finished this frame, signals not yet emitted
    bool m_manual = false;
    bool m_inAdvance = false;
};

/// Emits frame(dt) on every clock tick while started. For endless animations (indeterminate
/// progress) that are not spring-shaped. Stopped = zero cost; start only while visible.
class FupFrameTicker : public QObject, private FupClockClient
{
    Q_OBJECT
public:
    explicit FupFrameTicker(QObject *parent = nullptr) : QObject(parent) {}
    ~FupFrameTicker() override { FupClock::instance()->stop(this); }
    void start() { if (!m_active) { m_active = true; FupClock::instance()->start(this); } }
    void stop() { if (m_active) { m_active = false; FupClock::instance()->stop(this); } }
    bool isActive() const { return m_active; }
signals:
    void frame(qreal dt);
private:
    bool advance(qreal dt) override { m_dt = dt; return m_active; }
    void emitChanges() override { if (m_active) emit frame(m_dt); }
    bool m_active = false;
    qreal m_dt = 0;
};

#endif // FUP_CLOCK_H
