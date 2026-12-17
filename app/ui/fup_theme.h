#ifndef FUP_THEME_H
#define FUP_THEME_H

#include <QColor>
#include <QFont>
#include <QObject>
#include <QString>

class QPainter;
class QRectF;

/// Design tokens of the FUP UI kit (docs/design_system_fup.md, section 1) and the accessibility
/// switches every component reads. Everything is static; the singleton only emits signals.
///
/// Dark mode is decided from QApplication::palette() (window lightness < 128), so setting a dark
/// application palette re-themes the whole kit and every widget repaints on themeChanged().
class FupTheme : public QObject
{
    Q_OBJECT
public:
    enum class Token {
        Background, SecondaryBackground, GroupedBackground, SidebarFallback,
        Label, SecondaryLabel, TertiaryLabel, Separator,
        Fill, FillHover, FillPressed,
        Accent, AccentText, Success, Warning, Danger
    };

    /// Type roles (section 1.2). Sizes are proportions of the system font size.
    enum class Role { DisplayTitle, LargeTitle, Title, Lead, Headline, Body, Callout, Caption };

    /// Shadow levels (section 1.4).
    enum class Elevation { E0, E1, E2, E3 };

    /// Every focusable control reserves this many logical pixels on each side for the focus ring
    /// (3 px ring + 1 px gap). Layouts see widgets that are 8 px larger than their visual body.
    static constexpr int kFocusInset = 4;

    static FupTheme *instance();

    /// Installs the application event filter (palette/font change), the accessibility observer
    /// and the accessible-interface factory. Call once after QApplication exists. Idempotent.
    static void init();

    /// Token color for the current palette.
    static QColor color(Token token);
    /// Background of badges, banners and row icons: `c` at 14 % (light) or 20 % (dark).
    static QColor tint(const QColor &c);
    /// `c` with its alpha replaced by `alpha` (0..1).
    static QColor withAlpha(const QColor &c, qreal alpha);
    /// Text color on `bg`: white unless white would give less than 3:1 contrast, then black.
    static QColor onColor(const QColor &bg);
    /// Linear interpolation of two colors, channel by channel (alpha included), t in 0..1.
    static QColor mix(const QColor &a, const QColor &b, qreal t);
    /// Fill of the primary button: accent (light: accent.darker(112)).
    static QColor primaryFill();

    static QFont font(Role role, bool onMaterial = false);
    /// Line height as a multiple of the font size (section 1.2 table).
    static qreal lineHeightFactor(Role role);
    /// Pixel size of the role font (logical px).
    static qreal pixelSize(Role role);

    static bool isDark();
    /// Reduced motion: FUP setting ("auto" | "on" | "off") combined with the system switch.
    static bool reducedMotion();
    static bool reduceTransparency();
    /// Windows high contrast / macOS "Increase contrast". The kit draws opaque fills with a 2 px edge.
    static bool highContrast();

    /// FUP setting `ui/reducedMotion`: "auto" (default, follow the system), "on", "off". Also
    /// accepts "yes"/"no".
    static void setReducedMotionSetting(const QString &setting);
    /// Test/diagnostic overrides: -1 = none, 0 = off, 1 = on.
    static void setReducedMotionOverride(int value);
    static void setReduceTransparencyOverride(int value);
    /// Forces the accent color (tests and screenshots). Pass an invalid color to clear it.
    static void setAccentOverride(const QColor &accent);

    /// Draws the keyboard focus ring around `body` (3 px, accent 50 %, 1 px gap, radius + 4).
    /// `opacity` 0..1 for the fade. Draws outside `body`, inside kFocusInset.
    static void paintFocusRing(QPainter *p, const QRectF &body, qreal radius, qreal opacity = 1.0);
    /// Opacity of controls when disabled.
    static constexpr qreal kDisabledOpacity = 0.4;

signals:
    /// Palette, accent, font or accessibility switch changed: repaint everything.
    void themeChanged();

private:
    explicit FupTheme(QObject *parent = nullptr);
    bool eventFilter(QObject *watched, QEvent *event) override;
    void refreshSystemState();
};

#endif // FUP_THEME_H
