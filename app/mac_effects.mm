#include "mac_effects.h"

#ifdef Q_OS_MACOS
#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>

#include <QGuiApplication>
#include <QHash>
#include <QPointer>
#include <QRegularExpression>
#include <QWidget>
#include <QWindow>

#include <memory>
#include <vector>

namespace mac_effects {
namespace {

bool g_dockVisible = false;

/// Native effect views created by applyMaterial(), by handle. The view is retained manually
/// (CFRetain) so the file builds the same with or without ARC.
struct Entry
{
    QPointer<QWidget> window;
    CFTypeRef view = nullptr;
    /// BehindWindow blending only shows through a non-opaque window.
    bool needsTranslucentWindow = true;
};
QHash<int, Entry> g_entries;
int g_nextHandle = 1;

NSWindow *nativeWindow(QWidget *widget)
{
    // winId() is an NSView only on the cocoa platform plugin (not offscreen / minimal).
    if (!widget || QGuiApplication::platformName() != QLatin1String("cocoa"))
        return nil;
    QWidget *top = widget->window();
    // winId() creates the native window on demand; for a hidden widget this is still valid.
    NSView *view = (__bridge NSView *)reinterpret_cast<void *>(top->winId());
    return view.window;
}

NSRect nativeFrame(NSWindow *window, const QRect &r)
{
    const NSRect content = window.contentView.frame;
    return NSMakeRect(content.origin.x + r.x(),
                      content.origin.y + content.size.height - (r.y() + r.height()), r.width(),
                      r.height());
}

/// Puts `effect` right below the Qt content view, in the content view's frame view. Returns
/// false when the window has no content / frame view yet. Idempotent: an effect that already sits
/// below the content in that frame view is left alone; one in another view (the native window or
/// its frame view was replaced) or above the content is moved.
bool attachBelowContent(NSVisualEffectView *effect, NSWindow *nswin)
{
    NSView *content = nswin.contentView;
    NSView *frameView = content.superview;
    if (!effect || !content || !frameView)
        return false;
    if (effect.superview == frameView) {
        NSArray<NSView *> *subs = frameView.subviews;
        if ([subs indexOfObject:effect] < [subs indexOfObject:content])
            return true;
    }
    [effect removeFromSuperview];
    [frameView addSubview:effect positioned:NSWindowBelow relativeTo:content];
    return true;
}

NSVisualEffectMaterial nativeMaterial(Material m)
{
    if (@available(macOS 10.14, *)) {
        switch (m) {
        case Material::Sidebar: return NSVisualEffectMaterialSidebar;
        case Material::HUD: return NSVisualEffectMaterialHUDWindow;
        case Material::Popover: return NSVisualEffectMaterialPopover;
        case Material::Menu: return NSVisualEffectMaterialMenu;
        case Material::Sheet: return NSVisualEffectMaterialSheet;
        case Material::WindowBackground: return NSVisualEffectMaterialUnderWindowBackground;
        }
    }
    // macOS 10.13 and older: the closest pre-semantic materials.
    switch (m) {
    case Material::Sidebar: return NSVisualEffectMaterialSidebar;
    case Material::Menu: return NSVisualEffectMaterialMenu;
    default: return NSVisualEffectMaterialPopover;
    }
}

NSVisualEffectView *viewFor(int handle)
{
    auto it = g_entries.constFind(handle);
    if (it == g_entries.constEnd() || !it->view)
        return nil;
    return (__bridge NSVisualEffectView *)it->view;
}

NSColor *namedColor(const QString &name)
{
    if (name == QLatin1String("windowBackgroundColor")) return [NSColor windowBackgroundColor];
    if (name == QLatin1String("controlBackgroundColor")) return [NSColor controlBackgroundColor];
    if (name == QLatin1String("labelColor")) return [NSColor labelColor];
    if (name == QLatin1String("secondaryLabelColor")) return [NSColor secondaryLabelColor];
    if (name == QLatin1String("tertiaryLabelColor")) return [NSColor tertiaryLabelColor];
    if (name == QLatin1String("separatorColor")) {
        if (@available(macOS 10.14, *))
            return [NSColor separatorColor];
        return [NSColor gridColor];
    }
    if (name == QLatin1String("controlAccentColor")) {
        if (@available(macOS 10.14, *))
            return [NSColor controlAccentColor];
        return [NSColor alternateSelectedControlColor];
    }
    return nil;
}

QColor toQColor(NSColor *color)
{
    NSColor *rgb = [color colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
    if (!rgb)
        return QColor();
    return QColor::fromRgbF(rgb.redComponent, rgb.greenComponent, rgb.blueComponent,
                            rgb.alphaComponent);
}

CGImageRef cgImageFrom(const QImage &image)
{
    const QImage src = image.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef ctx = CGBitmapContextCreate(const_cast<uchar *>(src.constBits()), src.width(),
                                             src.height(), 8, src.bytesPerLine(), space,
                                             kCGImageAlphaPremultipliedLast);
    CGImageRef out = ctx ? CGBitmapContextCreateImage(ctx) : nullptr;
    if (ctx)
        CGContextRelease(ctx);
    CGColorSpaceRelease(space);
    return out;
}

} // namespace

// ------------------------------------------------------------------ Dock / notifications

void setDockVisible(bool visible)
{
    if (g_dockVisible == visible)
        return;
    g_dockVisible = visible;
    NSApplication *app = [NSApplication sharedApplication];
    if (visible) {
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        [app activateIgnoringOtherApps:YES];
    } else {
        [app setActivationPolicy:NSApplicationActivationPolicyAccessory];
    }
}

bool isDockVisible()
{
    return g_dockVisible;
}

int showAlert(int style, const QString &headline, const QString &informative, const QStringList &buttons,
              int cancelIndex, const QString &checkText, bool *checked)
{
    if (buttons.isEmpty())
        return -1;
    @autoreleasepool {
        [[NSApplication sharedApplication] activateIgnoringOtherApps:YES];
        NSAlert *alert = [[NSAlert alloc] init];
        alert.alertStyle = style == 2 ? NSAlertStyleCritical : (style == 1 ? NSAlertStyleWarning : NSAlertStyleInformational);
        alert.messageText = headline.toNSString();
        if (!informative.isEmpty())
            alert.informativeText = informative.toNSString();
        for (int i = 0; i < buttons.size(); ++i) {
            NSButton *button = [alert addButtonWithTitle:buttons.at(i).toNSString()];
            if (i == cancelIndex && i != 0)
                button.keyEquivalent = @"\033";   // Esc
        }
        NSButton *check = nil;
        if (!checkText.isEmpty()) {
            check = [NSButton checkboxWithTitle:checkText.toNSString() target:nil action:nil];
            check.state = (checked != nullptr && *checked) ? NSControlStateValueOn : NSControlStateValueOff;
            [check sizeToFit];
            alert.accessoryView = check;
        }
        const NSModalResponse response = [alert runModal];
        if (check != nil && checked != nullptr)
            *checked = check.state == NSControlStateValueOn;
#if !__has_feature(objc_arc)
        [alert release];
#endif
        const int index = int(response - NSAlertFirstButtonReturn);
        return (index >= 0 && index < buttons.size()) ? index : (cancelIndex >= 0 ? cancelIndex : buttons.size() - 1);
    }
}

void activateApplication()
{
    [[NSApplication sharedApplication] activateIgnoringOtherApps:YES];
}

extern "C" {
// Window-server calls (the Spaces API behind Mission Control). Stable for a decade, used by window managers.
int CGSMainConnectionID(void);
CFArrayRef CGSCopyManagedDisplaySpaces(int connection);
void CGSMoveWindowsToManagedSpace(int connection, CFArrayRef windows, uint64_t space);
}

void moveToDesktopIfFullScreen(QWidget *window)
{
    window->winId();
    NSWindow *nswin = nativeWindow(window);
    if (!nswin)
        return;
    const int cid = CGSMainConnectionID();
    CFArrayRef displays = CGSCopyManagedDisplaySpaces(cid);
    if (displays == nullptr)
        return;
    NSArray *list = CFBridgingRelease(displays);
    for (NSDictionary *display in list) {
        NSDictionary *current = display[@"Current Space"];
        // type 0: normal desktop, 4: full-screen app.
        if ([current[@"type"] intValue] != 4)
            continue;
        for (NSDictionary *space in display[@"Spaces"]) {
            if ([space[@"type"] intValue] == 0) {
                CGSMoveWindowsToManagedSpace(cid, (__bridge CFArrayRef)@[ @(nswin.windowNumber) ],
                                             [space[@"ManagedSpaceID"] unsignedLongLongValue]);
                return;
            }
        }
    }
}

void keepOnDesktop(QWidget *window)
{
    // The native window exists once winId() was asked for.
    window->winId();
    NSWindow *nswin = nativeWindow(window);
    if (!nswin)
        return;
    nswin.collectionBehavior = NSWindowCollectionBehaviorManaged | NSWindowCollectionBehaviorFullScreenPrimary;
}

void setFloatingLevel(QWidget *window)
{
    NSWindow *nswin = nativeWindow(window);
    if (!nswin)
        return;
    nswin.level = NSFloatingWindowLevel;
    nswin.collectionBehavior = nswin.collectionBehavior | NSWindowCollectionBehaviorCanJoinAllSpaces
                               | NSWindowCollectionBehaviorFullScreenAuxiliary;
    [nswin orderFrontRegardless];
}

void openNotificationSettings()
{
    openNotificationSettings(QString::fromNSString([[NSBundle mainBundle] bundleIdentifier]));
}

void openNotificationSettings(const QString &bundleIdentifier)
{
    NSString *urlString = nil;
    if (@available(macOS 13.0, *)) {
        // Only a plain reverse-DNS id goes into the URL.
        static const QRegularExpression plainId(QStringLiteral("^[A-Za-z0-9._-]{1,300}$"));
        NSString *bundleId = plainId.match(bundleIdentifier).hasMatch() ? bundleIdentifier.toNSString() : nil;
        urlString = bundleId.length > 0
                        ? [NSString stringWithFormat:
                              @"x-apple.systempreferences:com.apple.Notifications-Settings.extension?id=%@", bundleId]
                        : @"x-apple.systempreferences:com.apple.Notifications-Settings.extension";
    } else {
        urlString = @"x-apple.systempreferences:com.apple.preference.notifications";
    }
    [[NSWorkspace sharedWorkspace] openURL:[NSURL URLWithString:urlString]];
}

// ------------------------------------------------------------------ Materials

int applyMaterial(QWidget *window, const QRect &region, Material m, Blending b, int cornerRadius)
{
    NSWindow *nswin = nativeWindow(window);
    NSView *content = nswin.contentView;
    NSView *frameView = content.superview;
    if (!nswin || !content || !frameView)
        return -1;

    NSVisualEffectView *effect = [[NSVisualEffectView alloc] initWithFrame:nativeFrame(nswin, region)];
    effect.material = nativeMaterial(m);
    effect.blendingMode = b == Blending::BehindWindow ? NSVisualEffectBlendingModeBehindWindow
                                                      : NSVisualEffectBlendingModeWithinWindow;
    // Sidebars dim with the window like native ones; floating surfaces never look "inactive".
    effect.state = m == Material::Sidebar ? NSVisualEffectStateFollowsWindowActiveState
                                          : NSVisualEffectStateActive;
    effect.autoresizingMask = NSViewNotSizable;
    if (cornerRadius > 0) {
        effect.wantsLayer = YES;
        effect.layer.cornerRadius = cornerRadius;
        effect.layer.masksToBounds = YES;
    }
    // Below the Qt content view: Qt paints on top and leaves the region transparent.
    attachBelowContent(effect, nswin);

    Entry entry;
    entry.window = window->window();
    entry.view = CFRetain((__bridge CFTypeRef)effect);
    entry.needsTranslucentWindow = b == Blending::BehindWindow;
#if !__has_feature(objc_arc)
    [effect release];
#endif
    const int handle = g_nextHandle++;
    g_entries.insert(handle, entry);
    return handle;
}

void updateRegion(int handle, const QRect &region)
{
    NSVisualEffectView *effect = viewFor(handle);
    NSWindow *nswin = nativeWindow(g_entries.value(handle).window);
    if (effect && nswin)
        effect.frame = nativeFrame(nswin, region);
}

bool materialOnScreen(int handle, const QRect &region)
{
    NSVisualEffectView *effect = viewFor(handle);
    NSWindow *nswin = nativeWindow(g_entries.value(handle).window);
    if (!effect || !nswin)
        return false;
    if (!attachBelowContent(effect, nswin))
        return false;
    effect.frame = nativeFrame(nswin, region);
    const NSRect bounds = nswin.contentView.frame;
    const NSRect frame = effect.frame;
    return !effect.hidden && effect.window == nswin && frame.size.width > 0 && frame.size.height > 0
           && NSIntersectsRect(frame, bounds)
           && !(g_entries.value(handle).needsTranslucentWindow && nswin.isOpaque);
}

void setMaterialVisible(int handle, bool visible)
{
    if (NSVisualEffectView *effect = viewFor(handle))
        effect.hidden = !visible;
}

void setMaterialAppearance(int handle, int appearance)
{
    NSVisualEffectView *effect = viewFor(handle);
    if (!effect)
        return;
    if (@available(macOS 10.14, *)) {
        if (appearance == 1)
            effect.appearance = [NSAppearance appearanceNamed:NSAppearanceNameAqua];
        else if (appearance == 2)
            effect.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
        else
            effect.appearance = nil;
    }
}

void removeMaterial(int handle)
{
    auto it = g_entries.find(handle);
    if (it == g_entries.end())
        return;
    if (it->view) {
        NSVisualEffectView *effect = (__bridge NSVisualEffectView *)it->view;
        [effect removeFromSuperview];
        CFRelease(it->view);
    }
    g_entries.erase(it);
}

bool setSystemShadow(QWidget *window, bool enabled)
{
    NSWindow *nswin = nativeWindow(window);
    if (!nswin)
        return false;
    nswin.hasShadow = enabled ? YES : NO;
    [nswin invalidateShadow];
    // The shadow follows the rendered alpha; recompute once the first frame has been composed.
    dispatch_async(dispatch_get_main_queue(), ^{
        [nswin invalidateShadow];
    });
    return true;
}

void setPanelBehavior(QWidget *window)
{
    NSWindow *nswin = nativeWindow(window);
    if (!nswin)
        return;
    nswin.collectionBehavior = nswin.collectionBehavior | NSWindowCollectionBehaviorCanJoinAllSpaces
                               | NSWindowCollectionBehaviorFullScreenAuxiliary;
}

void useUnifiedTitleBar(QWidget *window, bool hideTitle)
{
    NSWindow *nswin = nativeWindow(window);
    if (!nswin)
        return;
    nswin.titlebarAppearsTransparent = YES;
    nswin.styleMask |= NSWindowStyleMaskFullSizeContentView;
    if (hideTitle)
        nswin.titleVisibility = NSWindowTitleHidden;
}

void setTrafficLightsVisible(QWidget *window, bool minimize, bool zoom)
{
    NSWindow *nswin = nativeWindow(window);
    if (!nswin)
        return;
    NSButton *mini = [nswin standardWindowButton:NSWindowMiniaturizeButton];
    NSButton *zoomButton = [nswin standardWindowButton:NSWindowZoomButton];
    mini.hidden = !minimize;
    mini.enabled = minimize;
    zoomButton.hidden = !zoom;
    zoomButton.enabled = zoom;
}

// ------------------------------------------------------------------ Native toolbar (NSToolbar)

} // namespace mac_effects

#if __has_feature(objc_arc)
#define FUP_AUTORELEASE(x) (x)
#else
#define FUP_AUTORELEASE(x) [(x) autorelease]
#endif

/// Delegate of the window toolbar. Owns the item descriptions and the activation callback. The
/// buttons are plain NSButtons in textured style (the toolbar style of AppKit): flat, with the
/// system hover / pressed / "on" look, template images and full accessibility information.
@interface FupToolbarDelegate : NSObject <NSToolbarDelegate>
{
@public
    QList<mac_effects::ToolbarItem> items;
    std::function<void(const QString &)> activated;
    NSMutableDictionary<NSString *, NSButton *> *buttons;
}
- (void)buttonClicked:(id)sender;
@end

namespace {

NSString *toolbarIdentifier(const mac_effects::ToolbarItem &item)
{
    switch (item.kind) {
    case mac_effects::ToolbarItem::Kind::FlexibleSpace: return NSToolbarFlexibleSpaceItemIdentifier;
    case mac_effects::ToolbarItem::Kind::Space: return NSToolbarSpaceItemIdentifier;
    case mac_effects::ToolbarItem::Kind::Button: break;
    }
    return item.id.toNSString();
}

/// SF Symbol when available, else the template fallback image. Never nil for a valid item
/// unless both are missing.
NSImage *toolbarImage(const mac_effects::ToolbarItem &item)
{
    const QString &name = item.checked && !item.checkedSymbol.isEmpty() ? item.checkedSymbol : item.symbol;
    NSImage *image = nil;
    if (@available(macOS 11.0, *)) {
        if (!name.isEmpty()) {
            image = [NSImage imageWithSystemSymbolName:name.toNSString()
                              accessibilityDescription:item.label.toNSString()];
        }
    }
    if (!image && !item.fallback.isNull()) {
        CGImageRef cg = mac_effects::cgImageFrom(item.fallback);
        if (cg) {
            const qreal dpr = item.fallback.devicePixelRatio() > 0 ? item.fallback.devicePixelRatio() : 1;
            image = FUP_AUTORELEASE([[NSImage alloc] initWithCGImage:cg
                                                                 size:NSMakeSize(item.fallback.width() / dpr,
                                                                                 item.fallback.height() / dpr)]);
            CGImageRelease(cg);
            image.accessibilityDescription = item.label.toNSString();
        }
    }
    if (item.destructive && image) {
        // Painted red by hand: the symbol is the mask, so the toolbar has no template to recolor.
        NSImage *mask = image;
        NSSize size = mask.size;
        NSImage *red = [NSImage imageWithSize:size flipped:NO drawingHandler:^BOOL(NSRect rect) {
            [mask drawInRect:rect];
            [[NSColor systemRedColor] set];
            NSRectFillUsingOperation(rect, NSCompositingOperationSourceIn);
            return YES;
        }];
        [red setTemplate:NO];
        return red;
    }
    [image setTemplate:YES];
    return image;
}

void applyButtonState(NSButton *button, const mac_effects::ToolbarItem &item)
{
    button.image = toolbarImage(item);
    button.enabled = item.enabled;
    button.toolTip = item.toolTip.isEmpty() ? nil : item.toolTip.toNSString();
    // VoiceOver reads the label; checkable buttons also report their on / off value.
    button.accessibilityLabel = item.label.toNSString();
    if (item.checkable)
        button.accessibilityValue = item.checked ? @"1" : @"0";
    button.state = item.checked ? NSControlStateValueOn : NSControlStateValueOff;
    if (@available(macOS 10.14, *))
        button.contentTintColor = item.destructive ? [NSColor systemRedColor] : nil;
}

struct ToolbarEntry
{
    QPointer<QWidget> window;
    CFTypeRef delegate = nullptr;
};
QList<ToolbarEntry> g_toolbars;

FupToolbarDelegate *delegateFor(QWidget *window)
{
    for (const ToolbarEntry &entry : qAsConst(g_toolbars)) {
        if (entry.window == window->window() && entry.delegate)
            return (__bridge FupToolbarDelegate *)entry.delegate;
    }
    return nil;
}

} // namespace

@implementation FupToolbarDelegate

- (NSArray<NSToolbarItemIdentifier> *)identifiers
{
    NSMutableArray *ids = [NSMutableArray array];
    for (const mac_effects::ToolbarItem &item : items)
        [ids addObject:toolbarIdentifier(item)];
    return ids;
}

- (NSArray<NSToolbarItemIdentifier> *)toolbarAllowedItemIdentifiers:(NSToolbar *)toolbar
{
    Q_UNUSED(toolbar);
    return [self identifiers];
}

- (NSArray<NSToolbarItemIdentifier> *)toolbarDefaultItemIdentifiers:(NSToolbar *)toolbar
{
    Q_UNUSED(toolbar);
    return [self identifiers];
}

- (NSToolbarItem *)toolbar:(NSToolbar *)toolbar
        itemForItemIdentifier:(NSToolbarItemIdentifier)identifier
    willBeInsertedIntoToolbar:(BOOL)flag
{
    Q_UNUSED(toolbar);
    Q_UNUSED(flag);
    for (const mac_effects::ToolbarItem &item : items) {
        if (item.kind != mac_effects::ToolbarItem::Kind::Button || item.id.toNSString() == nil
            || ![item.id.toNSString() isEqualToString:identifier])
            continue;
        NSButton *button = [[NSButton alloc] initWithFrame:NSMakeRect(0, 0, 38, 28)];
        button.bezelStyle = NSBezelStyleTexturedRounded;
        button.imagePosition = NSImageOnly;
        button.imageScaling = NSImageScaleProportionallyDown;
        [button setButtonType:item.checkable ? NSButtonTypePushOnPushOff : NSButtonTypeMomentaryPushIn];
        button.target = self;
        button.action = @selector(buttonClicked:);
        button.identifier = identifier;
        // A checkbox-like button flips its own state on click; the caller re-asserts the real
        // state through updateToolbarItem(), so the two never drift apart.
        applyButtonState(button, item);
        [buttons setObject:button forKey:identifier];
#if !__has_feature(objc_arc)
        [button release];
#endif
        NSToolbarItem *toolbarItem = FUP_AUTORELEASE([[NSToolbarItem alloc] initWithItemIdentifier:identifier]);
        toolbarItem.view = button;
        toolbarItem.label = item.label.toNSString();
        toolbarItem.paletteLabel = item.label.toNSString();
        toolbarItem.toolTip = item.toolTip.isEmpty() ? nil : item.toolTip.toNSString();
        if (@available(macOS 10.15, *))
            toolbarItem.bordered = NO;
        return toolbarItem;
    }
    return nil;
}

- (void)buttonClicked:(id)sender
{
    NSString *identifier = ((NSButton *)sender).identifier;
    if (!identifier || !activated)
        return;
    const QString id = QString::fromNSString(identifier);
    // Run after the click finished so the callback can safely rebuild the toolbar.
    auto callback = activated;
    dispatch_async(dispatch_get_main_queue(), ^{
        callback(id);
    });
}

@end

namespace mac_effects {

bool installToolbar(QWidget *window, const QList<ToolbarItem> &items,
                    std::function<void(const QString &id)> activated)
{
    NSWindow *nswin = nativeWindow(window);
    if (!nswin)
        return false;
    // Replace a previous toolbar of this window.
    for (int i = g_toolbars.size() - 1; i >= 0; --i) {
        if (!g_toolbars.at(i).window || g_toolbars.at(i).window == window->window()) {
            if (g_toolbars.at(i).delegate)
                CFRelease(g_toolbars.at(i).delegate);
            g_toolbars.removeAt(i);
        }
    }
    FupToolbarDelegate *delegate = [[FupToolbarDelegate alloc] init];
    delegate->items = items;
    delegate->activated = std::move(activated);
    delegate->buttons = [[NSMutableDictionary alloc] init];

    NSToolbar *toolbar = [[NSToolbar alloc] initWithIdentifier:@"org.santech.fup.main_toolbar"];
    toolbar.delegate = delegate;
    toolbar.displayMode = NSToolbarDisplayModeIconOnly;
    toolbar.allowsUserCustomization = NO;
    toolbar.autosavesConfiguration = NO;
    if (@available(macOS 11.0, *)) {
        // Unified: the toolbar shares the title bar row with the traffic lights.
        nswin.toolbarStyle = NSWindowToolbarStyleUnified;
        nswin.titlebarSeparatorStyle = NSTitlebarSeparatorStyleNone;
    }
    nswin.toolbar = toolbar;

    ToolbarEntry entry;
    entry.window = window->window();
    entry.delegate = CFRetain((__bridge CFTypeRef)delegate);
    g_toolbars.append(entry);
#if !__has_feature(objc_arc)
    [toolbar release];
    [delegate release];
#endif
    return true;
}

void updateToolbarItem(QWidget *window, const ToolbarItem &item)
{
    if (!window)
        return;
    FupToolbarDelegate *delegate = delegateFor(window);
    if (!delegate)
        return;
    for (ToolbarItem &stored : delegate->items) {
        if (stored.kind != ToolbarItem::Kind::Button || stored.id != item.id)
            continue;
        stored.label = item.label;
        stored.toolTip = item.toolTip;
        stored.enabled = item.enabled;
        stored.checked = item.checked;
        if (!item.symbol.isEmpty())
            stored.symbol = item.symbol;
        if (!item.checkedSymbol.isEmpty())
            stored.checkedSymbol = item.checkedSymbol;
        if (!item.fallback.isNull())
            stored.fallback = item.fallback;
        NSButton *button = [delegate->buttons objectForKey:item.id.toNSString()];
        if (button)
            applyButtonState(button, stored);
        return;
    }
}

void setToolbarVisible(QWidget *window, bool visible)
{
    NSWindow *nswin = nativeWindow(window);
    if (nswin && nswin.toolbar)
        nswin.toolbar.visible = visible;
}

int titleBarInset(QWidget *window)
{
    NSWindow *nswin = nativeWindow(window);
    if (!nswin || !(nswin.styleMask & NSWindowStyleMaskFullSizeContentView))
        return 0;
    const CGFloat inset = nswin.contentView.frame.size.height - nswin.contentLayoutRect.size.height;
    return inset > 0 ? int(inset + 0.5) : 0;
}

void registerSystemMenus(const QString &windowMenuTitle, const QString &helpMenuTitle)
{
    NSMenu *mainMenu = [NSApp mainMenu];
    if (!mainMenu)
        return;
    for (NSMenuItem *item in mainMenu.itemArray) {
        if (!item.submenu)
            continue;
        const QString title = QString::fromNSString(item.submenu.title);
        if (!windowMenuTitle.isEmpty() && title == windowMenuTitle)
            [NSApp setWindowsMenu:item.submenu];
        else if (!helpMenuTitle.isEmpty() && title == helpMenuTitle)
            [NSApp setHelpMenu:item.submenu];
    }
}


// ------------------------------------------------------------------ Accessibility and system

bool reduceTransparency()
{
    return [[NSWorkspace sharedWorkspace] accessibilityDisplayShouldReduceTransparency];
}

bool reduceMotion()
{
    return [[NSWorkspace sharedWorkspace] accessibilityDisplayShouldReduceMotion];
}

bool increaseContrast()
{
    return [[NSWorkspace sharedWorkspace] accessibilityDisplayShouldIncreaseContrast];
}

QColor systemColor(const QString &name)
{
    NSColor *color = namedColor(name);
    if (!color)
        return QColor();
    __block QColor result;
    auto resolve = ^{
        result = toQColor(color);
    };
    if (@available(macOS 11.0, *))
        [NSApp.effectiveAppearance performAsCurrentDrawingAppearance:resolve];
    else
        resolve();
    return result;
}

QColor accentColor()
{
    return systemColor(QStringLiteral("controlAccentColor"));
}

void hapticLevelChange()
{
    [[NSHapticFeedbackManager defaultPerformer]
        performFeedbackPattern:NSHapticFeedbackPatternLevelChange
               performanceTime:NSHapticFeedbackPerformanceTimeDefault];
}

void observeAccessibility(std::function<void()> changed)
{
    if (!changed)
        return;
    auto shared = std::make_shared<std::function<void()>>(std::move(changed));
    [[[NSWorkspace sharedWorkspace] notificationCenter]
        addObserverForName:NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification
                    object:nil
                     queue:[NSOperationQueue mainQueue]
                usingBlock:^(NSNotification *) {
                    (*shared)();
                }];
}

bool setFolderIcon(const QString &path, const QImage &badge, qreal sideFraction, qreal centerY,
                   bool engraved, const QImage &cutout)
{
    NSString *nsPath = path.toNSString();
    NSWorkspace *workspace = [NSWorkspace sharedWorkspace];
    if (badge.isNull())
        return [workspace setIcon:nil forFile:nsPath options:0];

    NSImage *folder = [workspace iconForFileType:NSFileTypeForHFSTypeCode(kGenericFolderIcon)];
    CGImageRef cg = cgImageFrom(badge);
    if (!folder || !cg)
        return false;
    const NSSize size = NSMakeSize(512, 512);
    NSImage *out = [[NSImage alloc] initWithSize:size];
    NSImage *badgeImage = [[NSImage alloc] initWithCGImage:cg size:NSZeroSize];
    CGImageRelease(cg);
    [out lockFocus];
    [folder drawInRect:NSMakeRect(0, 0, size.width, size.height)
              fromRect:NSZeroRect
             operation:NSCompositingOperationSourceOver
              fraction:1.0];
    // Centered on the folder body: the label area sits in the lower-middle of the folder.
    const CGFloat side = size.width * sideFraction;
    const NSRect rect = NSMakeRect((size.width - side) / 2, size.height * centerY - side / 2, side, side);
    if (!engraved) {
        [badgeImage drawInRect:rect
                      fromRect:NSZeroRect
                     operation:NSCompositingOperationSourceOver
                      fraction:1.0];
    } else {
        // Recessed look (Chrome/Parallels style): a shape is a dent in the folder face: light rim
        // on the lower edge, darker body, faint detail and an inner shadow along the upper edge
        // (light comes from above). With a `cutout` (the phone) the rest is a deep recess and the
        // cutout is a shallow, lighter opening of its own, so both read as different pieces.
        const NSSize gs = NSMakeSize(side, side);
        const NSRect full = NSMakeRect(0, 0, side, side);
        const CGFloat dy = side / 160.0;
        NSImage *cutImage = nil;
        CGImageRef cutCg = cutout.isNull() ? nullptr : cgImageFrom(cutout);
        if (cutCg) {
            cutImage = [[NSImage alloc] initWithCGImage:cutCg size:NSZeroSize];
            CGImageRelease(cutCg);
        }
        auto layerOf = ^NSImage *(void (^draw)(void)) {
            return [NSImage imageWithSize:gs flipped:NO drawingHandler:^BOOL(NSRect) {
                draw();
                return YES;
            }];
        };
        auto tinted = ^NSImage *(NSImage *shape, NSColor *color) {
            return layerOf(^{
                [shape drawInRect:full fromRect:NSZeroRect
                        operation:NSCompositingOperationSourceOver fraction:1.0];
                [color set];
                NSRectFillUsingOperation(full, NSCompositingOperationSourceIn);
            });
        };
        auto engrave = ^(NSImage *shape, NSColor *bodyColor, NSColor *shadowColor, NSImage *detail,
                         CGFloat detailFraction) {
            NSImage *light = tinted(shape, [NSColor colorWithWhite:1.0 alpha:0.9]);
            NSImage *rim = layerOf(^{
                [light drawInRect:NSOffsetRect(full, 0, -dy * 0.8) fromRect:NSZeroRect
                        operation:NSCompositingOperationSourceOver fraction:1.0];
                [shape drawInRect:full fromRect:NSZeroRect
                        operation:NSCompositingOperationDestinationOut fraction:1.0];
            });
            NSImage *body = tinted(shape, bodyColor);
            NSImage *inner = layerOf(^{
                [shadowColor set];
                NSRectFill(NSInsetRect(full, 3, 3));
                [shape drawInRect:NSOffsetRect(full, 0, -dy) fromRect:NSZeroRect
                        operation:NSCompositingOperationDestinationOut fraction:1.0];
                [shape drawInRect:full fromRect:NSZeroRect
                        operation:NSCompositingOperationDestinationIn fraction:1.0];
            });
            [rim drawInRect:rect fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1.0];
            [body drawInRect:rect fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1.0];
            if (detail)
                [detail drawInRect:rect fromRect:NSZeroRect
                         operation:NSCompositingOperationSourceOver fraction:detailFraction];
            [inner drawInRect:rect fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1.0];
        };
        NSColor *deepBody = [NSColor colorWithRed:0.10 green:0.30 blue:0.50 alpha:0.50];
        NSColor *deepShadow = [NSColor colorWithRed:0.04 green:0.18 blue:0.34 alpha:0.75];
        if (!cutImage) {
            engrave(badgeImage, deepBody, deepShadow, badgeImage, 0.25);
        } else {
            // Cutout grown by a thin gap so the two shapes do not touch.
            const CGFloat gap = side / 70.0;
            NSImage *grown = layerOf(^{
                for (int i = 0; i < 16; ++i) {
                    const CGFloat a = i * M_PI / 8.0;
                    [cutImage drawInRect:NSOffsetRect(full, cos(a) * gap, sin(a) * gap) fromRect:NSZeroRect
                               operation:NSCompositingOperationSourceOver fraction:1.0];
                }
            });
            NSImage *rest = layerOf(^{
                [badgeImage drawInRect:full fromRect:NSZeroRect
                             operation:NSCompositingOperationSourceOver fraction:1.0];
                [grown drawInRect:full fromRect:NSZeroRect
                        operation:NSCompositingOperationDestinationOut fraction:1.0];
            });
            NSImage *cutDetail = layerOf(^{
                [badgeImage drawInRect:full fromRect:NSZeroRect
                             operation:NSCompositingOperationSourceOver fraction:1.0];
                [cutImage drawInRect:full fromRect:NSZeroRect
                           operation:NSCompositingOperationDestinationIn fraction:1.0];
            });
            engrave(rest, deepBody, deepShadow, badgeImage, 0.22);
            engrave(cutImage, [NSColor colorWithRed:0.10 green:0.30 blue:0.50 alpha:0.16],
                    [NSColor colorWithRed:0.04 green:0.18 blue:0.34 alpha:0.45], cutDetail, 0.35);
#if !__has_feature(objc_arc)
            [cutImage release];
#endif
        }
    }
    [out unlockFocus];
    const bool ok = [workspace setIcon:out forFile:nsPath options:0];
#if !__has_feature(objc_arc)
    [out release];
    [badgeImage release];
#endif
    return ok;
}

QString debugDescribe(QWidget *window)
{
    NSWindow *nswin = nativeWindow(window);
    if (!nswin)
        return QString();
    QString out = QStringLiteral("window number=%1 opaque=%2 hasShadow=%3 collection=%4 alpha=%5\n")
                      .arg(int(nswin.windowNumber)).arg(nswin.isOpaque).arg(nswin.hasShadow)
                      .arg(int(nswin.collectionBehavior)).arg(nswin.alphaValue);
    for (NSView *view in nswin.contentView.superview.subviews) {
        out += QStringLiteral("  %1 frame=(%2,%3 %4x%5) hidden=%6")
                   .arg(QString::fromNSString(NSStringFromClass([view class])))
                   .arg(view.frame.origin.x).arg(view.frame.origin.y)
                   .arg(view.frame.size.width).arg(view.frame.size.height).arg(view.hidden);
        if ([view isKindOfClass:[NSVisualEffectView class]]) {
            NSVisualEffectView *effect = (NSVisualEffectView *)view;
            out += QStringLiteral(" material=%1 blending=%2 state=%3")
                       .arg(int(effect.material)).arg(int(effect.blendingMode)).arg(int(effect.state));
        }
        out += QLatin1Char('\n');
    }
    return out;
}

} // namespace mac_effects
#endif

// SF Symbol -> QImage (ARGB32 premultiplied), tinted with `color`.
QImage mac_effects::symbolImage(const QString &name, int px, const QColor &color)
{
    if (@available(macOS 11.0, *)) {
        NSImage *symbol = [NSImage imageWithSystemSymbolName:name.toNSString() accessibilityDescription:nil];
        if (symbol == nil)
            return QImage();
        NSImageSymbolConfiguration *cfg = [NSImageSymbolConfiguration configurationWithPointSize:px * 0.8
                                                                                           weight:NSFontWeightRegular
                                                                                            scale:NSImageSymbolScaleMedium];
        symbol = [symbol imageWithSymbolConfiguration:cfg];
        QImage out(px, px, QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::transparent);
        CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
        CGContextRef ctx = CGBitmapContextCreate(out.bits(), px, px, 8, out.bytesPerLine(), space,
                                                 kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Host);
        CGColorSpaceRelease(space);
        if (ctx == nullptr)
            return QImage();
        NSGraphicsContext *gc = [NSGraphicsContext graphicsContextWithCGContext:ctx flipped:NO];
        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:gc];
        const NSSize s = symbol.size;
        const CGFloat k = MIN(px / s.width, px / s.height);
        const NSRect target = NSMakeRect((px - s.width * k) / 2, (px - s.height * k) / 2, s.width * k, s.height * k);
        [symbol drawInRect:target];
        CGContextSetBlendMode(ctx, kCGBlendModeSourceIn);
        CGContextSetRGBFillColor(ctx, color.redF(), color.greenF(), color.blueF(), color.alphaF());
        CGContextFillRect(ctx, CGRectMake(0, 0, px, px));
        [NSGraphicsContext restoreGraphicsState];
        CGContextRelease(ctx);
        return out;
    }
    return QImage();
}
