#ifndef LAUNCHPAD_WINDOW_H
#define LAUNCHPAD_WINDOW_H

#include "launchpad_model.h"
#include "launchpad_settings.h"

#include <QIcon>
#include <QListView>
#include <QPixmap>
#include <QPoint>
#include <QPointer>
#include <QStyledItemDelegate>
#include <QWidget>

class QAction;
class QFrame;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QStackedWidget;
class QTimer;
class QToolButton;
class QMenu;
class QSpacerItem;
class QVariantAnimation;
class MacMaterial;
class FupBadge;
class FupField;
class FupLabel;

/// Delegate shared by the launchpad views: icon tiles, rows and the section headers.
class LaunchpadDelegate : public QStyledItemDelegate
{
public:
    enum class Mode { Tile, Row };

    explicit LaunchpadDelegate(Mode mode, QObject *parent = nullptr);
    void setIconSize(int size) { m_iconSize = size; }
    void setShowLabels(bool show) { m_showLabels = show; }
    void setShowSections(bool show) { m_showSections = show; }
    void setRowHeight(int height) { m_rowHeight = height; }
    /// Size of one tile cell (Mode::Tile).
    QSize cellSize() const;

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;

    static constexpr int kSectionHeight = 26;

private:
    bool hasSectionHeader(const QModelIndex &index) const;

    Mode m_mode;
    int m_iconSize = 64;
    bool m_showLabels = true;
    bool m_showSections = false;
    int m_rowHeight = 36;
};

/// List view of the launchpad: left click opens, Enter opens, typing goes to the search box,
/// pinned tiles can be dragged to reorder.
class LaunchpadAppView : public QListView
{
    Q_OBJECT
public:
    explicit LaunchpadAppView(QWidget *parent = nullptr);
    void setReorderable(bool reorderable);
    /// Spreads the free width over the columns so the tiles stay centered (grid views).
    void setAutoFitCells(const QSize &minCell);
    QModelIndex firstIndex() const;

signals:
    void appClicked(const QModelIndex &index);
    void appActivated(const QModelIndex &index);
    void typedText(const QString &text);
    void escapePressed();
    void reorderRequested(const QString &pkgId, int toRow);
    void viewFocused();

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void startDrag(Qt::DropActions supportedActions) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void refitCells();

    QPersistentModelIndex m_pressed;
    QString m_dragPkg;
    bool m_reorderable = false;
    QSize m_minCell;
};

/// The launchpad content without any window chrome: header (device icon, name, status),
/// search box with the style switcher, the four interchangeable views, the loading/offline
/// states and the footer. Embed it anywhere (a top-level LaunchpadWindow, or the Start menu
/// panel of a desktop shell). The host decides size, position and when to hide it: the view
/// only emits closeRequested(). It never launches anything: it emits appActivated().
class LaunchpadView : public QWidget
{
    Q_OBJECT
public:
    LaunchpadView(const QString &deviceId, const QString &deviceName, const QIcon &deviceIcon,
                  QWidget *parent = nullptr);
    ~LaunchpadView() override;

    QString deviceId() const { return m_deviceId; }
    LaunchpadStyle style() const { return m_settings.style; }
    LaunchpadModel *model() const { return m_model; }
    const LaunchpadSettings &settings() const { return m_settings; }

    /// Replaces the app list (labels are plain text; ids are validated).
    void setApps(const QList<LaunchpadApp> &apps);
    /// Adds one app, or refreshes its icon when it is already there.
    void addApp(const LaunchpadApp &app);
    /// Folder with the icon files (Defs::localIconsPath(deviceId)).
    void setIconsDirectory(const QString &dir);
    /// Call when an icon file arrived or changed; empty reloads all.
    void reloadIcons(const QString &pkgId = QString());
    void setDeviceName(const QString &name);
    void setDeviceIcon(const QIcon &icon);
    /// Offline with a saved list: shows a banner and disables the views. Offline without
    /// apps: shows the "phone offline" state.
    void setDeviceOnline(bool online);
    /// Shows "Reconectando..." in the footer for a few seconds.
    void showFooterMessage(const QString &message, int msec = 3000);
    /// The integration may say there is no native launcher support: hides "Add launcher".
    void setLauncherActionsEnabled(bool enabled);
    /// State of the desktop launcher of this Home ("Apps of <device>"): `supported` shows the
    /// menu item, `exists` flips its text between add and remove. Set by the host.
    void setHomeLauncherState(bool supported, bool exists);
    /// When true (default) settingsRequested also opens the settings dialog of this window.
    void setHandleSettingsInternally(bool handle) { m_handleSettings = handle; }
    /// Hides the title row (device icon, name, status). Default visible. The Search style
    /// never shows it.
    void setHeaderVisible(bool visible);
    /// Hides the footer (app count and resize grip). Default visible.
    void setFooterVisible(bool visible);
    /// Size the style wants inside the available screen area (the Search style grows and
    /// shrinks with its results; see preferredSizeChanged()).
    QSize preferredSize(const QRect &availableScreenArea) const;
    /// True while a context menu or a dialog opened from this view is up: a host that closes
    /// on focus loss must not close then.
    bool isMenuOpen() const { return m_menuOpen; }
    /// Remembers a position chosen by the user (the host calls it when it hides).
    void rememberPosition(const QPoint &pos);
    void focusSearch();
    void clearSearch();
    /// Changes style, saves it and relayouts.
    void setStyle(LaunchpadStyle style);
    /// Re-reads the per-device settings (after the settings dialog applied).
    void reloadSettings();
    /// Current text of the search box (for tests).
    QString searchText() const;
    void setSearchText(const QString &text);
    /// Number of apps the active view shows.
    int visibleCount() const;

public slots:
    /// Opens the per-device settings dialog (modal to this window).
    void openSettingsDialog();

signals:
    /// An app was chosen (click, Enter, "Open"). The integration launches it.
    void appActivated(const QString &deviceId, const QString &pkgId, const QString &activity);
    /// "add_launcher", "copy_link", "force_stop", "clear_cache", "clear_data" or "uninstall" from the
    /// context menu. Pin/unpin is handled here; the host does the rest.
    void appContextAction(const QString &deviceId, const QString &pkgId, const QString &action);
    void settingsRequested(const QString &deviceId);
    /// The user chose "Add/Remove desktop launcher"; the host adds or removes it.
    void homeLauncherRequested(const QString &deviceId);
    /// Emitted when the host pushes a new launcher state (the open settings dialog follows it).
    void homeLauncherStateChanged(bool supported, bool exists);
    void reconnectRequested(const QString &deviceId);
    /// "Actualizar lista" in the empty state: ask the phone for the launchers again.
    void refreshRequested(const QString &deviceId);
    void styleChanged(const QString &deviceId, const QString &styleId);
    /// Esc, Ctrl/Cmd+W, the close button, or an app opened with "close on open".
    void closeRequested();
    /// The Search style changed its wanted height (results appeared or vanished).
    void preferredSizeChanged();

protected:
    void changeEvent(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    enum class Content { Apps, Loading, Offline, TimedOut, NoResults };

    void buildUi();
    void applySettingsToViews();
    void applyStyleLayout();
    void updateContent();
    void updateFooter();
    void updateSearchHeight();
    void onSearchChanged(const QString &text);
    void selectFirstMatch();
    LaunchpadAppView *activeView() const;
    void activateIndex(LaunchpadAppView *view, const QModelIndex &index);
    void openCurrentOrFirst();
    void showContextMenu(LaunchpadAppView *view, const QPoint &pos);
    void forwardNavigation(QKeyEvent *event);
    void persist();
    void refreshGlyphs();
    void updateStartLayout();
    void handleEscape();
    void onEmptyButton();
    void toggleStartView();
    QString pkgAt(const QModelIndex &proxyIndex) const;
    QToolButton *makeToolButton(const QString &accessibleName);
    QIcon styleIcon(LaunchpadStyle style) const;
    QPixmap glyphPixmap(int kind, int size) const;
    QColor secondaryText() const;
    LaunchpadAppView *makeView(LaunchpadDelegate *delegate, LaunchpadProxy *proxy);

    QString m_deviceId;
    QString m_deviceName;
    QIcon m_deviceIcon;
    LaunchpadSettings m_settings;
    LaunchpadModel *m_model = nullptr;
    LaunchpadProxy *m_gridProxy = nullptr;
    LaunchpadProxy *m_pinnedProxy = nullptr;
    LaunchpadProxy *m_lettersProxy = nullptr;
    LaunchpadProxy *m_listProxy = nullptr;
    LaunchpadProxy *m_searchProxy = nullptr;
    LaunchpadDelegate *m_gridDelegate = nullptr;
    LaunchpadDelegate *m_pinnedDelegate = nullptr;
    LaunchpadDelegate *m_lettersDelegate = nullptr;
    LaunchpadDelegate *m_listDelegate = nullptr;
    LaunchpadDelegate *m_searchDelegate = nullptr;
    LaunchpadAppView *m_gridView = nullptr;
    LaunchpadAppView *m_pinnedView = nullptr;
    LaunchpadAppView *m_lettersView = nullptr;
    LaunchpadAppView *m_listView = nullptr;
    LaunchpadAppView *m_searchView = nullptr;
    QPointer<LaunchpadAppView> m_activeStartView;

    QWidget *m_header = nullptr;
    QLabel *m_deviceIconLabel = nullptr;
    FupLabel *m_titleLabel = nullptr;
    FupBadge *m_statusLabel = nullptr;
    FupField *m_searchField = nullptr;
    QLineEdit *m_search = nullptr;
    QSpacerItem *m_spacerLeft = nullptr;
    QSpacerItem *m_spacerRight = nullptr;
    QToolButton *m_styleButton = nullptr;
    QToolButton *m_settingsButton = nullptr;
    QMenu *m_styleMenu = nullptr;
    QAction *m_homeLauncherAction = nullptr;
    QList<QAction *> m_styleActions;
    QFrame *m_banner = nullptr;
    QLabel *m_bannerLabel = nullptr;
    QStackedWidget *m_contentStack = nullptr;
    QStackedWidget *m_viewStack = nullptr;
    QWidget *m_startPage = nullptr;
    QLabel *m_pinnedTitle = nullptr;
    QLabel *m_pinnedHint = nullptr;
    QLabel *m_allTitle = nullptr;
    QProgressBar *m_progress = nullptr;
    QLabel *m_emptyTitle = nullptr;
    QLabel *m_emptyBody = nullptr;
    QPushButton *m_emptyButton = nullptr;
    QWidget *m_footer = nullptr;
    FupLabel *m_countLabel = nullptr;
    QTimer *m_loadingTimer = nullptr;
    QTimer *m_messageTimer = nullptr;
    QString m_footerMessage;

    bool m_online = true;
    bool m_timedOut = false;
    bool m_handleSettings = true;
    bool m_showHeader = true;
    bool m_showFooter = true;
    bool m_launcherActions = true;
    bool m_homeLauncherSupported = false;
    bool m_homeLauncherExists = false;
    bool m_menuOpen = false;
    Content m_content = Content::Loading;
};

/// Top-level frameless menu-like popup around a LaunchpadView: rounded background with a soft
/// shadow, no title bar and no close button. It hides itself on focus loss (click outside,
/// switching app or space), on Esc / Cmd+W and, by default, after an app is opened
/// (LaunchpadSettings::closeOnOpen). It never activates or shows any other window.
///
/// Public API (stable):
///   showLaunchpad()          show at the style's default spot (cursor screen).
///   showAt(QPoint anchor)    show next to a global point (tray icon, button, click); the popup
///                            opens on the side with room and is clamped to the screen.
///   toggle() / toggleAt(p)   hide when visible, show otherwise (for tray/menu triggers).
///   signal appRequested(deviceId, pkgId, activity)  an app was chosen: launch it
///                            (same as appActivated, kept as the stable name).
///   signal dismissed()       the popup hid itself or was closed.
class LaunchpadWindow : public QWidget
{
    Q_OBJECT
public:
    LaunchpadWindow(const QString &deviceId, const QString &deviceName, const QIcon &deviceIcon,
                    QWidget *parent = nullptr);

    /// The embedded content, for everything that is not window chrome.
    LaunchpadView *view() const { return m_view; }
    QString deviceId() const { return m_view->deviceId(); }
    LaunchpadStyle style() const { return m_view->style(); }
    LaunchpadModel *model() const { return m_view->model(); }
    const LaunchpadSettings &settings() const { return m_view->settings(); }

    void setApps(const QList<LaunchpadApp> &apps) { m_view->setApps(apps); }
    void addApp(const LaunchpadApp &app) { m_view->addApp(app); }
    void setIconsDirectory(const QString &dir) { m_view->setIconsDirectory(dir); }
    void reloadIcons(const QString &pkgId = QString()) { m_view->reloadIcons(pkgId); }
    void setDeviceName(const QString &name);
    void setDeviceIcon(const QIcon &icon) { m_view->setDeviceIcon(icon); }
    void setDeviceOnline(bool online) { m_view->setDeviceOnline(online); }
    void showFooterMessage(const QString &message, int msec = 3000) { m_view->showFooterMessage(message, msec); }
    void setLauncherActionsEnabled(bool enabled) { m_view->setLauncherActionsEnabled(enabled); }
    void setHomeLauncherState(bool supported, bool exists) { m_view->setHomeLauncherState(supported, exists); }
    void setHandleSettingsInternally(bool handle) { m_view->setHandleSettingsInternally(handle); }
    void setStyle(LaunchpadStyle style) { m_view->setStyle(style); }
    void reloadSettings() { m_view->reloadSettings(); }
    QString searchText() const { return m_view->searchText(); }
    void setSearchText(const QString &text) { m_view->setSearchText(text); }
    int visibleCount() const { return m_view->visibleCount(); }

    /// For tests: disables closing when the window loses focus.
    void setCloseOnDeactivate(bool close) { m_closeOnDeactivate = close; }
    /// Clears the search, places the window for its style and shows it with focus.
    void showLaunchpad();
    /// Like showLaunchpad() but anchored to a global screen point.
    void showAt(const QPoint &globalAnchor);
    void toggle();
    void toggleAt(const QPoint &globalAnchor);

    /// Short entrance / exit animation (fade plus a few pixels of slide; fade only with reduced
    /// motion). On by default; hosts and tools can switch it off. While it is on, hide() finishes
    /// the exit animation before the window really hides, and isVisible() stays true until then.
    void setAnimated(bool animated) { m_animated = animated; }
    bool isAnimated() const { return m_animated; }
    /// True while the exit animation runs (the popup is going away; a new trigger brings it back).
    bool isHiding() const { return m_hiding; }

public slots:
    void openSettingsDialog() { m_view->openSettingsDialog(); }

signals:
    void appActivated(const QString &deviceId, const QString &pkgId, const QString &activity);
    /// Same as appActivated(); the stable name for hosts.
    void appRequested(const QString &deviceId, const QString &pkgId, const QString &activity);
    void appContextAction(const QString &deviceId, const QString &pkgId, const QString &action);
    void settingsRequested(const QString &deviceId);
    void homeLauncherRequested(const QString &deviceId);
    void reconnectRequested(const QString &deviceId);
    void refreshRequested(const QString &deviceId);
    void styleChanged(const QString &deviceId, const QString &styleId);
    void dismissed();

protected:
    void paintEvent(QPaintEvent *event) override;
    void changeEvent(QEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void moveEvent(QMoveEvent *event) override;

public:
    void setVisible(bool visible) override;

private:
    void place(const QPoint *anchor = nullptr);
    void applyNativeChrome();
    void animateTo(bool show);
    void applyProgress(double t);
    void finishHide();
    void scheduleCloseCheck();

    static constexpr int kShadow = 14;

    LaunchpadView *m_view = nullptr;
    bool m_closeOnDeactivate = true;
    bool m_userMoved = false;
    bool m_placing = false;

    // Native look (macOS): vibrancy behind the body, system shadow. Null elsewhere.
    MacMaterial *m_material = nullptr;
    bool m_systemShadow = false;

    // Entrance / exit animation.
    QVariantAnimation *m_anim = nullptr;
    bool m_animated = true;
    bool m_hiding = false;
    QPoint m_basePos;
    int m_slide = 8;   ///< Start offset in px; the sign points away from the anchored edge.
    double m_progress = 1.0;
};

#endif // LAUNCHPAD_WINDOW_H
