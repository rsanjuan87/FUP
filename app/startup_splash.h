#ifndef STARTUP_SPLASH_H
#define STARTUP_SPLASH_H

#include <QWidget>

class QTimer;

/// A small card with the FUP icon, the name and what is happening, shown while the desktop app starts
/// (loading the window, listing phones, checking tools can take a few seconds on a cold start). It
/// never takes the focus, sits above other windows and goes away by itself.
class StartupSplash : public QWidget
{
    Q_OBJECT
public:
    explicit StartupSplash(QWidget *parent = nullptr);

    /// Shows the card centered on the screen with the pointer (or the primary screen).
    void present();
    void setStatus(const QString &text);
    /// Fades out and deletes itself after `afterMs` (at least `minimumVisibleMs` since present()).
    void finishSoon(int afterMs = 0);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString status;
    QTimer *tick = nullptr;
    qreal phase = 0;
    qint64 shownAt = 0;
    bool finishing = false;
};

#endif // STARTUP_SPLASH_H
