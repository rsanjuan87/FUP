#ifndef MAC_EFFECTS_H
#define MAC_EFFECTS_H

#include <QColor>
#include <QImage>
#include <QList>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QtGlobal>
#include <functional>

class QWidget;

/// Thin native bridge for macOS: Dock lifecycle, NSVisualEffectView materials, window shadow and
/// spaces behaviour, accessibility switches, system colors, haptics. No Objective-C in this header.
/// On every other platform the functions are inline no-ops that report "not applied", so callers
/// always fall back to solid surfaces. Implementation: mac_effects.mm.
///
/// This header is a superset of app/ui/mac_effects.h (same declarations for the shared part).
namespace mac_effects {

enum class Material { Sidebar, HUD, Popover, Menu, Sheet, WindowBackground };
enum class Blending { BehindWindow, WithinWindow };

/// One entry of the native window toolbar (NSToolbar). Plain data, no Objective-C.
struct ToolbarItem
{
    enum class Kind { Button, FlexibleSpace, Space };
    Kind kind = Kind::Button;
    /// Stable identifier, also reported to the activation callback. Unique per toolbar.
    QString id;
    /// Short label: VoiceOver text and the text shown by "Use small size / text" overflow.
    QString label;
    QString toolTip;
    /// SF Symbol name (macOS 11+), drawn as a template so it follows light/dark, the accent and
    /// the active/inactive window state.
    QString symbol;
    /// Symbol used while checked (usually the ".fill" variant). Empty keeps `symbol`.
    QString checkedSymbol;
    /// Used when SF Symbols are missing (macOS < 11 or unknown name). Treated as a template:
    /// only its alpha channel matters.
    QImage fallback;
    bool checkable = false;
    bool checked = false;
    bool enabled = true;
    /// Drawn in the system red (the symbol is still a template, tinted): for actions that erase data.
    bool destructive = false;
};

#ifdef Q_OS_MACOS

// ------------------------------------------------------------------ Dock / notifications

/// Shows or hides the FUP icon in the Dock by switching the activation policy.
void setDockVisible(bool visible);
bool isDockVisible();
/// NSAlert. `style` 0 informational, 1 warning, 2 critical. `buttons` are listed default first;
/// `cancelIndex` (or -1) answers to Esc. `checkText` empty means no checkbox. Returns the index of the
/// pressed button.
int showAlert(int style, const QString &headline, const QString &informative, const QStringList &buttons,
              int cancelIndex, const QString &checkText, bool *checked);
/// Brings FUP to the front of the other applications (it is a menu bar app and is often not the
/// active one when it needs the user).
void activateApplication();
/// Keeps the window above ordinary windows (floating level) and visible in every Space and over
/// full-screen apps: a dialog must never end up behind another application.
void setFloatingLevel(QWidget *window);
/// Normal "managed" window: it lives on a desktop Space and never shares the Space of another app's
/// full-screen window (macOS then takes the user to the desktop when the window is shown).
void keepOnDesktop(QWidget *window);
/// When the Space in view is another app's full-screen window, moves `window` to a normal desktop Space
/// of the same display so that showing it takes the user to the desktop. No-op otherwise.
void moveToDesktopIfFullScreen(QWidget *window);
/// Opens the macOS notification-permission pane for FUP.
void openNotificationSettings();
/// Same, on the entry of another app (macOS 13+; older systems open the general list).
void openNotificationSettings(const QString &bundleId);

// ------------------------------------------------------------------ Materials

/// Puts an NSVisualEffectView under the Qt content of `window`, covering `region` (window widget
/// coordinates). Call after the window has a native handle (after show(), or after winId()).
/// For the content to be visible through it the widget must have Qt::WA_TranslucentBackground
/// (set before the first show) and must leave the region transparent in paintEvent.
/// Returns a handle (> 0) for updateRegion/removeMaterial, or -1 if the native view could not be
/// created. Never crashes on failure: the caller then paints a solid surface. Safe to call twice.
int applyMaterial(QWidget *window, const QRect &region, Material m, Blending b, int cornerRadius = 0);
/// Moves/resizes the effect view; call from resizeEvent.
void updateRegion(int handle, const QRect &region);
/// Shows or hides the effect view without destroying it.
void setMaterialVisible(int handle, bool visible);
/// Self-healing check of a material: re-attaches the effect view under the Qt content when its
/// window or frame view changed (or it was dropped), refreshes its frame to `region` and returns
/// true only when it can really be drawn: in a window, visible, non-empty frame inside the
/// window, not hidden and over a non-opaque window. Callers paint a fallback fill on false.
bool materialOnScreen(int handle, const QRect &region);
/// Forces the appearance of the effect view: 0 = follow the app, 1 = light (Aqua), 2 = dark.
/// Needed when FUP's own theme differs from the system one.
void setMaterialAppearance(int handle, int appearance);
void removeMaterial(int handle);

/// Gives the window the system drop shadow (it follows the alpha of the content, so the rounded
/// effect view casts a rounded shadow) and re-computes it. Returns false when there is no native
/// window. Call again after the content changed shape.
bool setSystemShadow(QWidget *window, bool enabled);
/// Menu-bar-like panel behaviour: the window shows over full-screen apps and in the active Space.
void setPanelBehavior(QWidget *window);

/// Full-size content view, transparent title bar, optional hidden title text.
void useUnifiedTitleBar(QWidget *window, bool hideTitle = true);
/// Hides and disables the minimize / zoom buttons when false (the close button stays).
void setTrafficLightsVisible(QWidget *window, bool minimize, bool zoom);

/// Installs a native NSToolbar (unified with the title bar on macOS 11+, items without borders)
/// built from `items`, in order. `activated(id)` runs on the main thread when a button is
/// clicked; the caller flips the checked state itself through updateToolbarItem(). The call
/// replaces a previous toolbar of the same window. Returns false without a native window.
bool installToolbar(QWidget *window, const QList<ToolbarItem> &items,
                    std::function<void(const QString &id)> activated);
/// Refreshes enabled / checked / label / tooltip / symbol of the button with `item.id`.
void updateToolbarItem(QWidget *window, const ToolbarItem &item);
void setToolbarVisible(QWidget *window, bool visible);
/// Height in points of the area the title bar and the toolbar cover over the content view when
/// the window uses a full-size content view (0 when unknown). Qt content must keep clear of it.
int titleBarInset(QWidget *window);
/// Registers the menus whose titles are given as the system "Window" and "Help" menus (window
/// list, Minimize/Zoom handling and the Help search field). Empty titles are skipped. Call after
/// the native menu bar exists (for instance from a zero-delay timer after the first show).
void registerSystemMenus(const QString &windowMenuTitle, const QString &helpMenuTitle);

// ------------------------------------------------------------------ Accessibility and system

bool reduceTransparency();
bool reduceMotion();
bool increaseContrast();
/// Resolves an NSColor by name: windowBackgroundColor, controlBackgroundColor, labelColor,
/// secondaryLabelColor, tertiaryLabelColor, separatorColor, controlAccentColor. Invalid QColor
/// when unknown. Resolved with the effective appearance of the application.
QColor systemColor(const QString &name);
QColor accentColor();
/// Trackpad "level change" haptic; does nothing without a trackpad.
void hapticLevelChange();
/// Calls `changed` (main thread) when the system accessibility display options change. Several
/// observers can coexist; they are never removed (they live as long as the application).
void observeAccessibility(std::function<void()> changed);
/// Sets the Finder icon of a folder: system folder icon plus `badge` (square image) centered above
/// the tab. A null `badge` restores the default icon. Returns false on failure.
/// `side` is the badge width as a fraction of the folder icon; `centerY` is the badge centre as a
/// fraction of the icon height measured from the bottom. `engraved` draws the badge as a recess in
/// the folder face (shadow on the upper edge, light on the lower rim) instead of a flat overlay.
/// `cutout` (same frame as `badge`, only its alpha matters) marks a part of the badge that is cut
/// out of the engraving as a shallower opening of its own (the phone against the laptop).
bool setFolderIcon(const QString &path, const QImage &badge, qreal side = 0.5, qreal centerY = 0.44,
                   bool engraved = false, const QImage &cutout = QImage());

/// Test/diagnostics helper: describes the native view tree of `window` (class names, frames,
/// materials). Empty when unavailable.
QString debugDescribe(QWidget *window);

/// SF Symbol drawn at `px` pixels (device pixels) in `color`; null image when the symbol is unknown.
QImage symbolImage(const QString &name, int px, const QColor &color);

#else

inline void setDockVisible(bool) {}
inline bool isDockVisible() { return true; }
inline void activateApplication() {}
inline int showAlert(int, const QString &, const QString &, const QStringList &, int, const QString &, bool *) { return -1; }
inline void setFloatingLevel(QWidget *) {}
inline void keepOnDesktop(QWidget *) {}
inline void moveToDesktopIfFullScreen(QWidget *) {}
inline void openNotificationSettings() {}
inline void openNotificationSettings(const QString &) {}
inline int applyMaterial(QWidget *, const QRect &, Material, Blending, int = 0) { return -1; }
inline void updateRegion(int, const QRect &) {}
inline void setMaterialVisible(int, bool) {}
inline bool materialOnScreen(int, const QRect &) { return false; }
inline void setMaterialAppearance(int, int) {}
inline void removeMaterial(int) {}
inline bool setSystemShadow(QWidget *, bool) { return false; }
inline void setPanelBehavior(QWidget *) {}
inline void useUnifiedTitleBar(QWidget *, bool = true) {}
inline void setTrafficLightsVisible(QWidget *, bool, bool) {}
inline bool installToolbar(QWidget *, const QList<ToolbarItem> &, std::function<void(const QString &)>) { return false; }
inline void updateToolbarItem(QWidget *, const ToolbarItem &) {}
inline void setToolbarVisible(QWidget *, bool) {}
inline int titleBarInset(QWidget *) { return 0; }
inline void registerSystemMenus(const QString &, const QString &) {}
inline bool reduceTransparency() { return false; }
inline bool reduceMotion() { return false; }
inline bool increaseContrast() { return false; }
inline QColor systemColor(const QString &) { return QColor(); }
inline QColor accentColor() { return QColor(); }
inline void hapticLevelChange() {}
inline void observeAccessibility(std::function<void()>) {}
inline bool setFolderIcon(const QString &, const QImage &, qreal = 0.5, qreal = 0.44, bool = false,
                          const QImage & = QImage())
{
    return false;
}
inline QString debugDescribe(QWidget *) { return QString(); }
inline QImage symbolImage(const QString &, int, const QColor &) { return QImage(); }

#endif

} // namespace mac_effects

#endif // MAC_EFFECTS_H
