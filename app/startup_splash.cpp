#include "startup_splash.h"

#include "popup_style.h"

#include <QApplication>
#include <QCursor>
#include <QDateTime>
#include <QGuiApplication>
#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QScreen>
#include <QTimer>

namespace {
constexpr int kWidth = 340;
constexpr int kHeight = 210;
constexpr int kMargin = 18;          // room for the shadow
constexpr int kMinimumVisibleMs = 900;   // a splash that flashes by is worse than none
}

StartupSplash::StartupSplash(QWidget *parent) : QWidget(parent)
{
    setWindowFlags(Qt::SplashScreen | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFixedSize(kWidth + 2 * kMargin, kHeight + 2 * kMargin);
    status = tr("Starting...", "splash.starting");
    tick = new QTimer(this);
    tick->setInterval(30);
    connect(tick, &QTimer::timeout, this, [this]() {
        phase += 0.018;
        if (phase > 1.0)
            phase = 0.0;
        update();
    });
}

void StartupSplash::present()
{
    QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
    if (screen == nullptr)
        screen = QGuiApplication::primaryScreen();
    if (screen != nullptr)
        move(screen->availableGeometry().center() - QPoint(width() / 2, height() / 2));
    shownAt = QDateTime::currentMSecsSinceEpoch();
    setWindowOpacity(0.0);
    show();
    raise();
    tick->start();
    auto *fade = new QPropertyAnimation(this, "windowOpacity", this);
    fade->setDuration(160);
    fade->setStartValue(0.0);
    fade->setEndValue(1.0);
    fade->start(QAbstractAnimation::DeleteWhenStopped);
    // The splash is shown before the event loop runs: paint it now.
    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
}

void StartupSplash::setStatus(const QString &text)
{
    status = text;
    update();
    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
}

void StartupSplash::finishSoon(int afterMs)
{
    if (finishing)
        return;
    finishing = true;
    const qint64 elapsed = QDateTime::currentMSecsSinceEpoch() - shownAt;
    const int wait = qMax(afterMs, int(qMax<qint64>(0, kMinimumVisibleMs - elapsed)));
    QTimer::singleShot(wait, this, [this]() {
        auto *fade = new QPropertyAnimation(this, "windowOpacity", this);
        fade->setDuration(220);
        fade->setStartValue(windowOpacity());
        fade->setEndValue(0.0);
        connect(fade, &QPropertyAnimation::finished, this, [this]() { deleteLater(); });
        fade->start(QAbstractAnimation::DeleteWhenStopped);
    });
}

void StartupSplash::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QPalette pal = QApplication::palette();
    const bool dark = popup_style::isDark(pal);
    const QRectF card(kMargin, kMargin, kWidth, kHeight);

    // Soft shadow: a few translucent rounded rects.
    for (int i = 10; i >= 1; --i) {
        QColor shadow(0, 0, 0, dark ? 10 : 7);
        p.setPen(Qt::NoPen);
        p.setBrush(shadow);
        p.drawRoundedRect(card.adjusted(-i, -i + 5, i, i + 5), 18 + i, 18 + i);
    }
    QPainterPath path;
    path.addRoundedRect(card, 18, 18);
    p.fillPath(path, dark ? QColor(0x23, 0x25, 0x2A) : QColor(0xFB, 0xFC, 0xFE));
    p.setPen(QPen(dark ? QColor(255, 255, 255, 30) : QColor(0, 0, 0, 28), 1));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);

    // Icon, name, status.
    const QPixmap icon = QIcon(QStringLiteral(":/icon_mac")).pixmap(QSize(88, 88) * devicePixelRatioF());
    const QRectF iconRect(card.center().x() - 44, card.top() + 26, 88, 88);
    p.drawPixmap(iconRect, icon, QRectF(icon.rect()));
    QFont nameFont = font();
    nameFont.setPixelSize(20);
    nameFont.setBold(true);
    p.setFont(nameFont);
    p.setPen(dark ? QColor(0xF2, 0xF4, 0xF7) : QColor(0x14, 0x16, 0x1A));
    p.drawText(QRectF(card.left(), iconRect.bottom() + 8, card.width(), 28), Qt::AlignCenter, QStringLiteral("FUP"));
    QFont statusFont = font();
    statusFont.setPixelSize(13);
    p.setFont(statusFont);
    p.setPen(dark ? QColor(0xA4, 0xA8, 0xB0) : QColor(0x62, 0x66, 0x6E));
    p.drawText(QRectF(card.left() + 16, iconRect.bottom() + 38, card.width() - 32, 20), Qt::AlignCenter,
               QFontMetrics(statusFont).elidedText(status, Qt::ElideRight, int(card.width()) - 32));

    // Sliding bar.
    const QRectF track(card.left() + 60, card.bottom() - 26, card.width() - 120, 4);
    p.setPen(Qt::NoPen);
    p.setBrush(dark ? QColor(255, 255, 255, 36) : QColor(0, 0, 0, 24));
    p.drawRoundedRect(track, 2, 2);
    const qreal segment = track.width() * 0.3;
    const qreal x = track.left() + (track.width() + segment) * phase - segment;
    p.setClipRect(track);
    p.setBrush(QColor(0x1A, 0x82, 0x47));
    p.drawRoundedRect(QRectF(x, track.top(), segment, track.height()), 2, 2);
}
