#include "fup_theme.h"

#include "fup_native.h"
#include "../platform_style.h"

#include <QApplication>
#include <QEvent>
#include <QFontDatabase>
#include <QHash>
#include <QPainter>
#include <QPalette>
#include <QPainterPath>
#include <QSettings>
#include <QtMath>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

extern void fupInstallAccessibleFactory();

namespace {

struct State {
    QString motionSetting = QStringLiteral("auto");
    int motionOverride = -1;
    int transparencyOverride = -1;
    QColor accentOverride;
    bool systemReduceMotion = false;
    bool systemReduceTransparency = false;
    bool systemHighContrast = false;
    bool initialized = false;
    QHash<int, QFont> fonts;
};

State &st()
{
    static State s;
    return s;
}

struct RoleSpec {
    qreal ratio;
    QFont::Weight weight;
    qreal tracking;   // px at 13 pt body
    qreal lineHeight; // multiple of font size
};

RoleSpec spec(FupTheme::Role r)
{
    switch (r) {
    case FupTheme::Role::DisplayTitle: return {2.60, QFont::Bold, -0.68, 1.10};
    case FupTheme::Role::LargeTitle:   return {2.00, QFont::Bold, -0.39, 1.15};
    case FupTheme::Role::Title:        return {1.55, QFont::DemiBold, -0.20, 1.20};
    case FupTheme::Role::Lead:         return {1.15, QFont::Normal, -0.05, 1.45};
    case FupTheme::Role::Headline:     return {1.00, QFont::DemiBold, -0.08, 1.30};
    case FupTheme::Role::Body:         return {1.00, QFont::Normal, 0.0, 1.40};
    case FupTheme::Role::Callout:      return {0.92, QFont::Normal, 0.0, 1.35};
    case FupTheme::Role::Caption:      return {0.85, QFont::Medium, 0.07, 1.30};
    }
    return {1.0, QFont::Normal, 0.0, 1.4};
}

QFont baseFont()
{
    // System font (Segoe UI Variable on Windows 11 when installed; unchanged on macOS and Linux).
    return platform_style::systemFont();
}

qreal relativeLuminance(const QColor &c)
{
    auto lin = [](qreal v) { return v <= 0.03928 ? v / 12.92 : qPow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * lin(c.redF()) + 0.7152 * lin(c.greenF()) + 0.0722 * lin(c.blueF());
}

} // namespace

FupTheme::FupTheme(QObject *parent) : QObject(parent) {}

FupTheme *FupTheme::instance()
{
    static FupTheme *self = new FupTheme(qApp);
    return self;
}

void FupTheme::init()
{
    State &s = st();
    if (s.initialized || !qApp)
        return;
    s.initialized = true;
    FupTheme *t = instance();
    qApp->installEventFilter(t);
    t->refreshSystemState();
    fup_native::observeAccessibility([t]() {
        t->refreshSystemState();
        emit t->themeChanged();
    });
    fupInstallAccessibleFactory();
}

void FupTheme::refreshSystemState()
{
    State &s = st();
    s.systemReduceMotion = fup_native::reduceMotion();
    s.systemReduceTransparency = fup_native::reduceTransparency();
    s.systemHighContrast = fup_native::increaseContrast();
#ifdef Q_OS_WIN
    BOOL animations = TRUE;
    if (SystemParametersInfo(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0))
        s.systemReduceMotion = !animations;
    QSettings personalize(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"),
                          QSettings::NativeFormat);
    s.systemReduceTransparency = personalize.value(QStringLiteral("EnableTransparency"), 1).toInt() == 0;
    HIGHCONTRAST hc;
    hc.cbSize = sizeof(hc);
    if (SystemParametersInfo(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0))
        s.systemHighContrast = (hc.dwFlags & HCF_HIGHCONTRASTON) != 0;
#endif
}

bool FupTheme::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == qApp) {
        switch (event->type()) {
        case QEvent::ApplicationPaletteChange:
        case QEvent::ApplicationFontChange:
            st().fonts.clear();
            emit themeChanged();
            break;
        default:
            break;
        }
    }
    return QObject::eventFilter(watched, event);
}

bool FupTheme::isDark()
{
    return qApp && qApp->palette().color(QPalette::Window).lightness() < 128;
}

bool FupTheme::reducedMotion()
{
    const State &s = st();
    if (s.motionOverride >= 0)
        return s.motionOverride == 1;
    if (s.motionSetting == QLatin1String("on") || s.motionSetting == QLatin1String("yes"))
        return true;
    if (s.motionSetting == QLatin1String("off") || s.motionSetting == QLatin1String("no"))
        return false;
    return s.systemReduceMotion;
}

bool FupTheme::reduceTransparency()
{
    const State &s = st();
    if (s.transparencyOverride >= 0)
        return s.transparencyOverride == 1;
    return s.systemReduceTransparency || s.systemHighContrast;
}

bool FupTheme::highContrast()
{
    return st().systemHighContrast;
}

void FupTheme::setReducedMotionSetting(const QString &setting)
{
    st().motionSetting = setting.isEmpty() ? QStringLiteral("auto") : setting;
    if (st().initialized)
        emit instance()->themeChanged();
}

void FupTheme::setReducedMotionOverride(int value)
{
    st().motionOverride = value;
    if (st().initialized)
        emit instance()->themeChanged();
}

void FupTheme::setReduceTransparencyOverride(int value)
{
    st().transparencyOverride = value;
    if (st().initialized)
        emit instance()->themeChanged();
}

void FupTheme::setAccentOverride(const QColor &accent)
{
    st().accentOverride = accent;
    if (st().initialized)
        emit instance()->themeChanged();
}

QColor FupTheme::withAlpha(const QColor &c, qreal alpha)
{
    QColor out = c;
    out.setAlphaF(qBound<qreal>(0.0, alpha, 1.0));
    return out;
}

QColor FupTheme::mix(const QColor &a, const QColor &b, qreal t)
{
    t = qBound<qreal>(0.0, t, 1.0);
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t, a.alphaF() + (b.alphaF() - a.alphaF()) * t);
}

QColor FupTheme::tint(const QColor &c)
{
    return withAlpha(c, isDark() ? 0.20 : 0.14);
}

QColor FupTheme::onColor(const QColor &bg)
{
    const qreal l = relativeLuminance(bg);
    const qreal contrastWhite = 1.05 / (l + 0.05);
    return contrastWhite >= 3.0 ? QColor(Qt::white) : QColor(0x1D, 0x1D, 0x1F);
}

QColor FupTheme::color(Token token)
{
    const bool d = isDark();
    switch (token) {
    case Token::Background:          return d ? QColor(0x1E, 0x1E, 0x20) : QColor(0xF6, 0xF6, 0xF8);
    case Token::SecondaryBackground: return d ? QColor(0x2B, 0x2B, 0x2E) : QColor(0xFF, 0xFF, 0xFF);
    case Token::GroupedBackground:   return d ? QColor(0x16, 0x16, 0x18) : QColor(0xED, 0xED, 0xF0);
    case Token::SidebarFallback:     return d ? QColor(0x26, 0x26, 0x2A) : QColor(0xE9, 0xE9, 0xEC);
    case Token::Label:               return d ? QColor(0xF5, 0xF5, 0xF7) : QColor(0x1D, 0x1D, 0x1F);
    case Token::SecondaryLabel:      return d ? QColor(235, 235, 245, 153) : QColor(60, 60, 67, 153);
    case Token::TertiaryLabel:       return d ? QColor(235, 235, 245, 77) : QColor(60, 60, 67, 77);
    case Token::Separator:           return d ? QColor(255, 255, 255, 26) : QColor(0, 0, 0, 26);
    case Token::Fill:                return withAlpha(color(Token::Label), d ? 0.08 : 0.06);
    case Token::FillHover:           return withAlpha(color(Token::Label), d ? 0.12 : 0.10);
    case Token::FillPressed:         return withAlpha(color(Token::Label), d ? 0.16 : 0.14);
    case Token::Accent: {
        const State &s = st();
        if (s.accentOverride.isValid())
            return s.accentOverride;
        QColor a = fup_native::accentColor();
#ifndef Q_OS_MACOS
        if (!a.isValid())
            a = platform_style::accentColor(); // Windows accent; invalid elsewhere
        if (!a.isValid() && qApp)
            a = qApp->palette().color(QPalette::Highlight);
#endif
        if (a.isValid())
            return a;
        return d ? QColor(0x0A, 0x84, 0xFF) : QColor(0x00, 0x7A, 0xFF);
    }
    case Token::AccentText: {
        const QColor a = color(Token::Accent);
        return d ? a.lighter(108) : a.darker(112);
    }
    case Token::Success: return d ? QColor(0x30, 0xD1, 0x58) : QColor(0x34, 0xC7, 0x59);
    case Token::Warning: return d ? QColor(0xFF, 0x9F, 0x0A) : QColor(0xFF, 0x95, 0x00);
    case Token::Danger:  return d ? QColor(0xFF, 0x45, 0x3A) : QColor(0xFF, 0x3B, 0x30);
    }
    return QColor();
}

QColor FupTheme::primaryFill()
{
    const QColor a = color(Token::Accent);
    return isDark() ? a : a.darker(112);
}

QFont FupTheme::font(Role role, bool onMaterial)
{
    State &s = st();
    const int key = int(role) * 2 + (onMaterial ? 1 : 0);
    auto it = s.fonts.constFind(key);
    if (it != s.fonts.constEnd())
        return *it;
    QFont f = baseFont();
    qreal body = f.pointSizeF();
    if (body <= 0)
        body = 13.0;
    const RoleSpec sp = spec(role);
    f.setPointSizeF(body * sp.ratio);
    QFont::Weight w = sp.weight;
    if (onMaterial && w == QFont::Normal)
        w = QFont::Medium;
    f.setWeight(w);
    const qreal scale = body / 13.0;
    f.setLetterSpacing(QFont::AbsoluteSpacing, sp.tracking * scale + (onMaterial ? 0.1 : 0.0));
    f.setStyleStrategy(QFont::PreferAntialias);
    s.fonts.insert(key, f);
    return f;
}

qreal FupTheme::lineHeightFactor(Role role)
{
    return spec(role).lineHeight;
}

qreal FupTheme::pixelSize(Role role)
{
    const QFont f = font(role);
    return QFontInfo(f).pixelSize();
}

void FupTheme::paintFocusRing(QPainter *p, const QRectF &body, qreal radius, qreal opacity)
{
    if (opacity <= 0.0)
        return;
    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);
    QColor c = color(Token::Accent);
    c.setAlphaF(0.5 * qBound<qreal>(0.0, opacity, 1.0));
    QPen pen(c, 3.0);
    pen.setJoinStyle(Qt::RoundJoin);
    p->setPen(pen);
    p->setBrush(Qt::NoBrush);
    // Stroke centered 2.5 px outside the body: covers 1..4 px outside it (1 px gap, 3 px ring).
    const QRectF r = body.adjusted(-2.5, -2.5, 2.5, 2.5);
    p->drawRoundedRect(r, radius + 2.5, radius + 2.5);
    p->restore();
}
