#include "popup_style.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QStandardPaths>
#include <QPainter>
#include <QPainterPath>
#include <QTextBoundaryFinder>
#include <QtMath>

#ifdef Q_OS_WIN
#include <windows.h>
#include <shellapi.h>
#endif

namespace popup_style {

bool isDark(const QPalette &palette)
{
    return qGray(palette.color(QPalette::Window).rgb()) < 128;
}

QColor cardFill(const QPalette &palette)
{
    QColor fill = palette.color(QPalette::Window);
    if (isDark(palette))
        fill = fill.lighter(106);
    return fill;
}

QColor cardBorder(const QPalette &palette)
{
    return palette.color(QPalette::Mid);
}

QColor secondaryText(const QPalette &palette)
{
    QColor color = palette.color(QPalette::PlaceholderText);
    if (!color.isValid() || color.alpha() == 0) {
        color = palette.color(QPalette::WindowText);
        color.setAlphaF(0.65);
    }
    return color;
}

QColor semantic(Role role)
{
    return role == Role::Answer ? QColor(0x2E, 0x7D, 0x32) : QColor(0xC6, 0x28, 0x28);
}

QPixmap glyph(Glyph kind, const QColor &color, int size, qreal dpr)
{
    QPixmap pixmap(QSize(size, size) * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal s = size;
    QPen pen(color, qMax<qreal>(1.4, s / 11), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    switch (kind) {
    case Glyph::Close:
        p.drawLine(QPointF(s * 0.25, s * 0.25), QPointF(s * 0.75, s * 0.75));
        p.drawLine(QPointF(s * 0.75, s * 0.25), QPointF(s * 0.25, s * 0.75));
        break;
    case Glyph::More:
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        for (int i = 0; i < 3; ++i)
            p.drawEllipse(QPointF(s * (0.22 + 0.28 * i), s * 0.5), s * 0.07, s * 0.07);
        break;
    case Glyph::Send: {
        QPainterPath path;
        path.moveTo(s * 0.18, s * 0.5);
        path.lineTo(s * 0.82, s * 0.5);
        path.moveTo(s * 0.55, s * 0.22);
        path.lineTo(s * 0.82, s * 0.5);
        path.lineTo(s * 0.55, s * 0.78);
        p.drawPath(path);
        break;
    }
    case Glyph::Answer:
    case Glyph::Reject:
    case Glyph::HangUp:
    case Glyph::Phone: {
        // Handset: a thick bridge with a blob at each end. Answer is tilted, reject and hang
        // up are laid flat (the classic "hang up" shape).
        p.translate(s / 2, s / 2);
        if (kind == Glyph::Answer || kind == Glyph::Phone)
            p.rotate(-45);
        p.translate(-s / 2, -s / 2);
        const QPointF center(s * 0.5, s * 0.72);
        const qreal radius = s * 0.36;
        p.setPen(QPen(color, s * 0.2, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(QRectF(center.x() - radius, center.y() - radius, radius * 2, radius * 2),
                  25 * 16, 130 * 16);
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        for (const qreal angle : {25.0, 155.0}) {
            const qreal rad = qDegreesToRadians(angle);
            p.drawEllipse(QPointF(center.x() + radius * qCos(rad), center.y() - radius * qSin(rad)),
                          s * 0.13, s * 0.13);
        }
        break;
    }
    case Glyph::Listen:
        p.drawArc(QRectF(s * 0.1, s * 0.15, s * 0.8, s * 0.8), 30 * 16, 120 * 16);
        p.drawArc(QRectF(s * 0.25, s * 0.3, s * 0.5, s * 0.5), 30 * 16, 120 * 16);
        p.setBrush(color);
        p.drawEllipse(QPointF(s * 0.5, s * 0.62), s * 0.05, s * 0.05);
        break;
    case Glyph::Alert:
        p.drawEllipse(QRectF(s * 0.1, s * 0.1, s * 0.8, s * 0.8));
        p.drawLine(QPointF(s * 0.5, s * 0.28), QPointF(s * 0.5, s * 0.55));
        p.setBrush(color);
        p.drawEllipse(QPointF(s * 0.5, s * 0.72), s * 0.03, s * 0.03);
        break;
    case Glyph::Check: {
        QPainterPath path;
        path.moveTo(s * 0.2, s * 0.55);
        path.lineTo(s * 0.42, s * 0.76);
        path.lineTo(s * 0.8, s * 0.26);
        p.drawPath(path);
        break;
    }
    case Glyph::Link: {
        // Two rounded links, tilted 45 degrees, overlapping in the middle.
        p.translate(s / 2, s / 2);
        p.rotate(-45);
        p.translate(-s / 2, -s / 2);
        p.drawRoundedRect(QRectF(s * 0.08, s * 0.35, s * 0.52, s * 0.3), s * 0.15, s * 0.15);
        p.drawRoundedRect(QRectF(s * 0.40, s * 0.35, s * 0.52, s * 0.3), s * 0.15, s * 0.15);
        break;
    }
    }
    return pixmap;
}

QPixmap roundedPixmap(const QPixmap &source, int size, int radius, qreal dpr)
{
    QPixmap out(QSize(size, size) * dpr);
    out.setDevicePixelRatio(dpr);
    out.fill(Qt::transparent);
    if (source.isNull())
        return out;
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(0, 0, size, size), radius, radius);
    p.setClipPath(clip);
    const QPixmap scaled = source.scaled(QSize(size, size) * dpr, Qt::KeepAspectRatio,
                                         Qt::SmoothTransformation);
    const QSizeF logical = QSizeF(scaled.size()) / dpr;
    p.drawPixmap(QPointF((size - logical.width()) / 2, (size - logical.height()) / 2), scaled);
    return out;
}

QPixmap avatar(const QString &name, const QPalette &palette, int size, qreal dpr)
{
    QPixmap out(QSize(size, size) * dpr);
    out.setDevicePixelRatio(dpr);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(palette.color(QPalette::Mid));
    p.drawEllipse(QRectF(0, 0, size, size));
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        const QPixmap phone = glyph(Glyph::Phone, palette.color(QPalette::WindowText),
                                    size * 3 / 5, dpr);
        const int offset = (size - size * 3 / 5) / 2;
        p.drawPixmap(offset, offset, phone);
    } else {
        // First grapheme, so an emoji or a combined letter is not cut in half.
        QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, trimmed);
        const int end = finder.toNextBoundary();
        const QString letter = trimmed.left(end > 0 ? end : 1).toUpper();
        QFont font = QGuiApplication::font();
        font.setPixelSize(size * 11 / 20);
        font.setBold(true);
        p.setFont(font);
        p.setPen(palette.color(QPalette::WindowText));
        p.drawText(QRectF(0, 0, size, size), Qt::AlignCenter, letter);
    }
    return out;
}

bool reducedMotion(const QString &setting)
{
    if (setting == QLatin1String("on"))
        return true;
    if (setting == QLatin1String("off"))
        return false;
#if defined(Q_OS_MAC)
    return popupStyleMacReducedMotion();
#elif defined(Q_OS_WIN)
    BOOL animations = TRUE;
    if (SystemParametersInfo(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0))
        return !animations;
    return false;
#else
    return false;
#endif
}

Corner corner(const QString &setting, Corner automatic)
{
    if (setting == QLatin1String("topCenter"))
        return Corner::TopCenter;
    if (setting == QLatin1String("topRight"))
        return Corner::TopRight;
    if (setting == QLatin1String("bottomRight"))
        return Corner::BottomRight;
    if (setting == QLatin1String("topLeft"))
        return Corner::TopLeft;
    if (setting == QLatin1String("bottomLeft"))
        return Corner::BottomLeft;
    return automatic;
}

void playNotificationSound()
{
    static QElapsedTimer last;
    if (last.isValid() && last.elapsed() < 700)
        return;
    last.start();
#if defined(Q_OS_MAC)
    popupStyleMacPlaySound();
#elif defined(Q_OS_WIN)
    // The "Default Beep" sound of the user's sound scheme.
    MessageBeep(MB_ICONASTERISK);
#else
    static const QString canberra = QStandardPaths::findExecutable(QStringLiteral("canberra-gtk-play"));
    static const QString paplay = QStandardPaths::findExecutable(QStringLiteral("paplay"));
    if (!canberra.isEmpty()) {
        QProcess::startDetached(canberra, {QStringLiteral("-i"), QStringLiteral("message-new-instant"),
                                           QStringLiteral("-d"), QStringLiteral("FUP")});
    } else if (!paplay.isEmpty()
               && QFileInfo::exists(QStringLiteral("/usr/share/sounds/freedesktop/stereo/message.oga"))) {
        QProcess::startDetached(paplay, {QStringLiteral("/usr/share/sounds/freedesktop/stereo/message.oga")});
    } else {
        QApplication::beep();
    }
#endif
}

bool systemIsBusy()
{
#ifdef Q_OS_WIN
    QUERY_USER_NOTIFICATION_STATE state = QUNS_ACCEPTS_NOTIFICATIONS;
    if (SUCCEEDED(SHQueryUserNotificationState(&state)))
        return state != QUNS_ACCEPTS_NOTIFICATIONS;
#endif
    return false;
}

QString sanitizePlain(const QString &text, int maxLength)
{
    QString out;
    out.reserve(qMin(text.size(), maxLength));
    for (const QChar c : text.left(maxLength)) {
        const ushort u = c.unicode();
        const bool control = u < 0x20 || u == 0x7f || (u >= 0x80 && u < 0xa0);
        if (c == QLatin1Char('\n'))
            out.append(c);
        else if (c == QLatin1Char('\t') || c == QLatin1Char('\r'))
            out.append(QLatin1Char(' '));
        else if (!control)
            out.append(c);
    }
    return out;
}

} // namespace popup_style
