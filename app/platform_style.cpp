#include "platform_style.h"

#include <QApplication>
#include <QEvent>
#include <QFontDatabase>
#include <QImage>
#include <QPainter>
#include <QPixmap>
#include <QToolBar>

#include "linux_theme.h"
#include "ui/fup_theme.h"
#include "windows_effects.h"

#ifdef Q_OS_WIN
#include <QPointer>
#endif

namespace platform_style {

void install(QApplication &app)
{
#if defined(Q_OS_WIN)
    windows_effects::install(app, []() {
        // Accent, dark mode or high contrast changed: the kit reads them live, so repaint it.
        emit FupTheme::instance()->themeChanged();
    });
#elif defined(Q_OS_LINUX)
    linux_theme::install(app);
#else
    Q_UNUSED(app);
#endif
}

QFont systemFont()
{
    QFont font = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
#ifdef Q_OS_WIN
    static const bool variable = []() {
        if (qEnvironmentVariableIntValue("FUP_NO_VARIABLE_FONT") != 0)
            return false;
        // Segoe UI Variable ships with Windows 11 (build 22000); it is absent on Windows 10.
        if (windows_effects::buildNumber() < 22000)
            return false;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        return QFontDatabase::families().contains(QStringLiteral("Segoe UI Variable Text"));
#else
        QFontDatabase db;
        return db.families().contains(QStringLiteral("Segoe UI Variable Text"));
#endif
    }();
    if (variable)
        font.setFamily(QStringLiteral("Segoe UI Variable Text"));
#endif
    return font;
}

QColor accentColor()
{
#ifdef Q_OS_WIN
    return windows_effects::accentColor();
#else
    // Linux: the desktop platform theme already maps its accent to QPalette::Highlight, which is
    // the caller's fallback; macOS: answered by mac_effects.
    return QColor();
#endif
}

QPalette darkPalette()
{
    QPalette p;
    const QColor window(0x20, 0x20, 0x20);
    const QColor base(0x1B, 0x1B, 0x1B);
    const QColor text(0xF3, 0xF3, 0xF3);
    const QColor disabled(0x8A, 0x8A, 0x8A);
    const QColor highlight(0x00, 0x78, 0xD4);
    p.setColor(QPalette::Window, window);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, base);
    p.setColor(QPalette::AlternateBase, QColor(0x26, 0x26, 0x26));
    p.setColor(QPalette::ToolTipBase, QColor(0x2B, 0x2B, 0x2B));
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::Button, QColor(0x2D, 0x2D, 0x2D));
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::BrightText, QColor(Qt::white));
    p.setColor(QPalette::Light, QColor(0x3C, 0x3C, 0x3C));
    p.setColor(QPalette::Midlight, QColor(0x34, 0x34, 0x34));
    p.setColor(QPalette::Mid, QColor(0x28, 0x28, 0x28));
    p.setColor(QPalette::Dark, QColor(0x14, 0x14, 0x14));
    p.setColor(QPalette::Shadow, QColor(Qt::black));
    p.setColor(QPalette::Link, QColor(0x60, 0xCD, 0xFF));
    p.setColor(QPalette::LinkVisited, QColor(0xB4, 0x8E, 0xE0));
    p.setColor(QPalette::Highlight, highlight);
    p.setColor(QPalette::HighlightedText, QColor(Qt::white));
    p.setColor(QPalette::PlaceholderText, disabled);
    for (QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, role, disabled);
    p.setColor(QPalette::Disabled, QPalette::Highlight, QColor(0x3A, 0x3A, 0x3A));
    return p;
}

QIcon monochromeIcon(const QIcon &source, const QColor &color, const QSize &logicalSize)
{
    QIcon out;
    if (source.isNull() || !logicalSize.isValid())
        return out;
    for (int scale = 1; scale <= 3; ++scale) {
        QPixmap pm = source.pixmap(logicalSize * scale);
        if (pm.isNull())
            continue;
        QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        QPainter p(&img);
        p.setCompositionMode(QPainter::CompositionMode_SourceIn);
        p.fillRect(img.rect(), color);
        p.end();
        QPixmap tinted = QPixmap::fromImage(img);
        tinted.setDevicePixelRatio(pm.devicePixelRatio() > 0 ? pm.devicePixelRatio() : scale);
        out.addPixmap(tinted);
    }
    return out;
}

QIcon themedIcon(const QString &themeName, const QString &fallbackResource)
{
#ifdef Q_OS_LINUX
    if (!themeName.isEmpty() && QIcon::hasThemeIcon(themeName))
        return QIcon::fromTheme(themeName);
#else
    Q_UNUSED(themeName);
#endif
    return QIcon(fallbackResource);
}

#ifdef Q_OS_WIN
namespace {

/// Rebuilds the flat toolbar stylesheet when the palette changes (light <-> dark).
class ToolBarPolisher : public QObject
{
public:
    explicit ToolBarPolisher(QToolBar *bar) : QObject(bar), bar_(bar) { apply(); }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == bar_ && event->type() == QEvent::PaletteChange)
            apply();
        return QObject::eventFilter(watched, event);
    }

private:
    static QString rgba(const QColor &c, int alpha)
    {
        return QStringLiteral("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(alpha);
    }

    void apply()
    {
        if (bar_.isNull())
            return;
        const QColor fg = bar_->palette().color(QPalette::WindowText);
        const QString sheet = QStringLiteral(
            "QToolBar { border: none; spacing: 2px; padding: 2px 6px; }"
            "QToolBar::separator { background: %1; width: 1px; margin: 6px 4px; }"
            "QToolButton { border: 1px solid transparent; border-radius: 4px; padding: 4px; background: transparent; }"
            "QToolButton:hover { background: %2; }"
            "QToolButton:pressed, QToolButton:checked { background: %3; }"
            "QToolButton:disabled { background: transparent; }")
                                  .arg(rgba(fg, 40), rgba(fg, 20), rgba(fg, 36));
        if (sheet != lastSheet_) {
            lastSheet_ = sheet;
            bar_->setStyleSheet(sheet);
        }
    }

    QPointer<QToolBar> bar_;
    QString lastSheet_;
};

} // namespace
#endif

void polishToolBar(QToolBar *bar)
{
#ifdef Q_OS_WIN
    if (bar == nullptr || windows_effects::highContrast())
        return;
    auto *polisher = new ToolBarPolisher(bar);
    bar->installEventFilter(polisher);
#else
    Q_UNUSED(bar);
#endif
}

} // namespace platform_style
