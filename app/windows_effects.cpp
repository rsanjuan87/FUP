#include "windows_effects.h"

#include <QApplication>
#include <QColor>
#include <QWidget>

#ifdef Q_OS_WIN

#include <QAbstractNativeEventFilter>
#include <QEvent>
#include <QLibrary>
#include <QPalette>
#include <QSettings>
#include <QStyle>
#include <QStyleFactory>
#include <QTimer>
#include <QWindow>

#include <windows.h>

#include "platform_style.h"

namespace windows_effects {
namespace {

// Values from dwmapi.h, spelled out so an old SDK still builds.
constexpr unsigned kDwmaUseImmersiveDarkModeBefore20H1 = 19;
constexpr unsigned kDwmaUseImmersiveDarkMode = 20;
constexpr unsigned kDwmaWindowCornerPreference = 33;
constexpr unsigned kDwmaSystemBackdropType = 38;
constexpr int kDwmwcpDefault = 0;
constexpr int kDwmwcpRound = 2;
constexpr int kDwmsbtNone = 1;
constexpr int kDwmsbtMainWindow = 2;      // Mica
constexpr int kDwmsbtTransientWindow = 3; // Acrylic
constexpr int kDwmsbtTabbedWindow = 4;    // Mica Alt
constexpr UINT kWmDwmColorizationColorChanged = 0x0320;
constexpr int kBuildWindows11 = 22000;
constexpr int kBuildBackdrop = 22621;

struct Margins { int left, right, top, bottom; };
struct OsVersionInfo { quint32 size, major, minor, build, platform; wchar_t csd[128]; };

using DwmSetWindowAttributeFn = HRESULT(WINAPI *)(HWND, DWORD, const void *, DWORD);
using DwmExtendFrameFn = HRESULT(WINAPI *)(HWND, const Margins *);
using RtlGetVersionFn = LONG(WINAPI *)(OsVersionInfo *);

QLibrary &dwmLibrary()
{
    static QLibrary lib(QStringLiteral("dwmapi"));
    return lib;
}

DwmSetWindowAttributeFn dwmSetWindowAttribute()
{
    static DwmSetWindowAttributeFn fn = reinterpret_cast<DwmSetWindowAttributeFn>(
        dwmLibrary().resolve("DwmSetWindowAttribute"));
    return fn;
}

DwmExtendFrameFn dwmExtendFrame()
{
    static DwmExtendFrameFn fn = reinterpret_cast<DwmExtendFrameFn>(
        dwmLibrary().resolve("DwmExtendFrameIntoClientArea"));
    return fn;
}

HWND hwndOf(QWidget *window)
{
    if (window == nullptr || !window->isWindow())
        return nullptr;
    QWindow *handle = window->windowHandle();
    if (handle == nullptr)
        return nullptr; // not created yet: callers run on Show, when it exists
    return reinterpret_cast<HWND>(handle->winId());
}

bool setAttribute(HWND hwnd, unsigned attribute, int value)
{
    DwmSetWindowAttributeFn fn = dwmSetWindowAttribute();
    if (fn == nullptr || hwnd == nullptr)
        return false;
    return SUCCEEDED(fn(hwnd, attribute, &value, sizeof(value)));
}

bool appIsDark()
{
    return QApplication::palette().color(QPalette::Window).lightness() < 128;
}

/// Top-level windows that should get the title bar / corner treatment.
bool isDecoratedTopLevel(const QWidget *w)
{
    if (!w->isWindow())
        return false;
    switch (w->windowFlags() & Qt::WindowType_Mask) {
    case Qt::Window:
    case Qt::Dialog:
        return true;
    default:
        return false;
    }
}

/// Frameless tool windows (popups drawn by FUP) that do not paint their own translucent shape.
bool isFramelessPanel(const QWidget *w)
{
    return w->isWindow() && (w->windowFlags() & Qt::FramelessWindowHint)
           && !w->testAttribute(Qt::WA_TranslucentBackground)
           && (w->windowFlags() & Qt::WindowType_Mask) != Qt::ToolTip
           && (w->windowFlags() & Qt::WindowType_Mask) != Qt::Popup;
}

void decorate(QWidget *w)
{
    HWND hwnd = hwndOf(w);
    if (hwnd == nullptr)
        return;
    if (isDecoratedTopLevel(w) && !(w->windowFlags() & Qt::FramelessWindowHint)) {
        setDarkTitleBar(w, appIsDark());
        // Windows 11 rounds framed windows by itself; this only re-asserts the default.
        if (buildNumber() >= kBuildWindows11)
            setAttribute(hwnd, kDwmaWindowCornerPreference, kDwmwcpDefault);
    } else if (isFramelessPanel(w) && buildNumber() >= kBuildWindows11) {
        setAttribute(hwnd, kDwmaWindowCornerPreference, kDwmwcpRound);
    }
}

void decorateAllVisible()
{
    const QWidgetList tops = QApplication::topLevelWidgets();
    for (QWidget *w : tops) {
        if (w->isVisible())
            decorate(w);
    }
}

class Controller : public QObject, public QAbstractNativeEventFilter
{
public:
    Controller(QApplication &app, std::function<void()> onChange)
        : QObject(&app), app_(app), onChange_(std::move(onChange))
    {
        originalStyle_ = app.style() ? app.style()->objectName() : QString();
        originalPalette_ = QApplication::palette();
        refreshTimer_.setSingleShot(true);
        refreshTimer_.setInterval(150);
        QObject::connect(&refreshTimer_, &QTimer::timeout, this, [this]() { refresh(false); });
        app.installEventFilter(this);
        app.installNativeEventFilter(this);
        refresh(true);
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Show && watched->isWidgetType()) {
            auto *w = static_cast<QWidget *>(watched);
            if (w->isWindow())
                decorate(w);
        }
        return QObject::eventFilter(watched, event);
    }

    // Qt 5 passes `long *`, Qt 6 `qintptr *`.
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    bool nativeEventFilter(const QByteArray &eventType, void *message, qintptr *) override
#else
    bool nativeEventFilter(const QByteArray &eventType, void *message, long *) override
#endif
    {
        if (eventType != "windows_generic_MSG" && eventType != "windows_dispatcher_MSG")
            return false;
        const MSG *msg = static_cast<const MSG *>(message);
        if (msg == nullptr)
            return false;
        switch (msg->message) {
        case WM_SETTINGCHANGE:
        case WM_THEMECHANGED:
        case kWmDwmColorizationColorChanged:
            // Theme changes arrive in bursts: coalesce them.
            refreshTimer_.start();
            break;
        default:
            break;
        }
        return false; // never consume: Qt must still see the message
    }

private:
    void refresh(bool initial)
    {
        const bool wantDark = isSystemDark() && !highContrast();
        if (wantDark != darkApplied_) {
            darkApplied_ = wantDark;
            if (wantDark) {
                if (QStyle *fusion = QStyleFactory::create(QStringLiteral("Fusion")))
                    app_.setStyle(fusion);
                QApplication::setPalette(platform_style::darkPalette());
            } else if (!initial) {
                // Back to the native style and the palette Qt had before.
                QStyle *native = originalStyle_.isEmpty() ? nullptr : QStyleFactory::create(originalStyle_);
                if (native != nullptr)
                    app_.setStyle(native);
                QApplication::setPalette(originalPalette_);
            }
        }
        decorateAllVisible();
        if (!initial && onChange_)
            onChange_();
    }

    QApplication &app_;
    std::function<void()> onChange_;
    QTimer refreshTimer_;
    QString originalStyle_;
    QPalette originalPalette_;
    bool darkApplied_ = false;
};

} // namespace

int buildNumber()
{
    static const int build = []() -> int {
        QLibrary ntdll(QStringLiteral("ntdll"));
        RtlGetVersionFn fn = reinterpret_cast<RtlGetVersionFn>(ntdll.resolve("RtlGetVersion"));
        if (fn == nullptr)
            return 0;
        OsVersionInfo info = {};
        info.size = sizeof(info);
        if (fn(&info) != 0) // STATUS_SUCCESS
            return 0;
        return int(info.build);
    }();
    return build;
}

bool isSystemDark()
{
    QSettings personalize(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"),
                          QSettings::NativeFormat);
    bool ok = false;
    const int light = personalize.value(QStringLiteral("AppsUseLightTheme")).toInt(&ok);
    return ok && light == 0; // missing value (before 1809): light
}

bool highContrast()
{
    HIGHCONTRAST hc;
    hc.cbSize = sizeof(hc);
    hc.dwFlags = 0;
    hc.lpszDefaultScheme = nullptr;
    if (!SystemParametersInfo(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0))
        return false;
    return (hc.dwFlags & HCF_HIGHCONTRASTON) != 0;
}

QColor accentColor()
{
    QSettings dwm(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\DWM"), QSettings::NativeFormat);
    bool ok = false;
    // AccentColor is 0xAABBGGRR (Windows 10+); ColorizationColor is 0xAARRGGBB.
    // toLongLong + mask: a DWORD with the top bit set may come back as a negative int.
    const quint32 abgr = quint32(dwm.value(QStringLiteral("AccentColor")).toLongLong(&ok) & 0xFFFFFFFFLL);
    if (ok)
        return QColor(int(abgr & 0xFF), int((abgr >> 8) & 0xFF), int((abgr >> 16) & 0xFF));
    const quint32 argb = quint32(dwm.value(QStringLiteral("ColorizationColor")).toLongLong(&ok) & 0xFFFFFFFFLL);
    if (ok)
        return QColor(int((argb >> 16) & 0xFF), int((argb >> 8) & 0xFF), int(argb & 0xFF));
    return QColor();
}

bool transparencyEnabled()
{
    QSettings personalize(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"),
                          QSettings::NativeFormat);
    return personalize.value(QStringLiteral("EnableTransparency"), 1).toInt() != 0;
}

void install(QApplication &app, std::function<void()> onSystemChange)
{
    static bool installed = false;
    if (installed)
        return;
    installed = true;
    new Controller(app, std::move(onSystemChange)); // owned by the application
}

bool setDarkTitleBar(QWidget *window, bool dark)
{
    HWND hwnd = hwndOf(window);
    if (hwnd == nullptr || highContrast())
        return false;
    const int value = dark ? 1 : 0;
    // 20 on Windows 10 20H1 and later, 19 on 1809 to 1909; an unknown attribute just fails.
    return setAttribute(hwnd, kDwmaUseImmersiveDarkMode, value)
           || setAttribute(hwnd, kDwmaUseImmersiveDarkModeBefore20H1, value);
}

bool setRoundedCorners(QWidget *window, bool rounded)
{
    if (buildNumber() < kBuildWindows11)
        return false;
    return setAttribute(hwndOf(window), kDwmaWindowCornerPreference, rounded ? kDwmwcpRound : kDwmwcpDefault);
}

bool setBackdrop(QWidget *window, Backdrop backdrop)
{
    HWND hwnd = hwndOf(window);
    if (hwnd == nullptr || buildNumber() < kBuildBackdrop || highContrast() || !transparencyEnabled())
        return false;
    int type = kDwmsbtNone;
    switch (backdrop) {
    case Backdrop::Mica: type = kDwmsbtMainWindow; break;
    case Backdrop::Acrylic: type = kDwmsbtTransientWindow; break;
    case Backdrop::MicaAlt: type = kDwmsbtTabbedWindow; break;
    case Backdrop::None: type = kDwmsbtNone; break;
    }
    if (!setAttribute(hwnd, kDwmaSystemBackdropType, type))
        return false;
    DwmExtendFrameFn extend = dwmExtendFrame();
    if (extend != nullptr && type != kDwmsbtNone) {
        const Margins all = {-1, -1, -1, -1}; // sheet of glass: the backdrop fills the client area
        extend(hwnd, &all);
    }
    return true;
}

} // namespace windows_effects

#else // !Q_OS_WIN: stubs

namespace windows_effects {

int buildNumber() { return 0; }
bool isSystemDark() { return false; }
bool highContrast() { return false; }
QColor accentColor() { return QColor(); }
bool transparencyEnabled() { return true; }
void install(QApplication &, std::function<void()>) {}
bool setDarkTitleBar(QWidget *, bool) { return false; }
bool setRoundedCorners(QWidget *, bool) { return false; }
bool setBackdrop(QWidget *, Backdrop) { return false; }

} // namespace windows_effects

#endif
