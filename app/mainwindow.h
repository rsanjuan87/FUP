#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QDebug>
#include <QMainWindow>
#include <functional>
#include <QMouseEvent>
#include <QProcess>
#include <QPushButton>
#include <QThread>
#include <QVBoxLayout>
#include <QSystemTrayIcon>
#include <QToolButton>
#include <QElapsedTimer>
#include <QHash>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <memory>

#include "Device.h"
#include "brand_catalog.h"
#include "mac_effects.h"
#include "mac_notifications.h"
#include "WrapLayout.h"
#include "apk_installer.h"
#include "device_maintenance.h"
#include "adb_wifi_connector.h"
#include <QDateTime>
#include <QHash>
#include <QPointer>
#include "install_progress_dialog.h"
#include "phone_app_actions.h"
#include "config.h"
#include "devicesmanager.h"
#include "server.h"
#include "native_launcher_writer.h"
#include "notification_popup.h"
#include "call_popup.h"
#include "device_status_widget.h"
#include "device_card_widget.h"
#include "device_profiles.h"

class OtpRulesUpdater;
class QAction;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QProgressBar;
class QNetworkAccessManager;
class QStackedWidget;
class QTabBar;
class QVBoxLayout;
class AppButton;
class DeviceCenter;
class DeviceSettingsPanel;
class BrandLogos;
class FupBadge;
class FupButton;
class FupLabel;
class LaunchpadWindow;

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE



class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QSystemTrayIcon *tray, QMenu *trayMenu, HttpServer *server, QWidget *parent = nullptr);
    ~MainWindow();

    // void getIcon(QString remotePath);
    Device *currentDevice();
    void requestLoadDevices();

    // Starts a phone app (scrcpy window) on the current device. Used by the app buttons
    // and by the fup:// URL flow. Ignored unless deviceId is the current device.
    // onPhoneScreen = true opens the app on the mirrored main display of the phone instead of
    // a virtual display, whatever the coherence setting is.
    void launchApp(const QString &deviceId, const QString &pkgId, const QString &label,
                   bool onPhoneScreen = false);
public slots:
    // fup://launch request from a native launcher: selects the device, looks the app up
    // in its launcher list and starts it. Unknown device or package is ignored (qWarning).
    void handleLaunchRequest(QString deviceId, QString pkgId);
    /// Install .apk / .aab files on a connected phone: asks which one when several are connected
    /// (menu or icons, see Settings > General), or installs / asks at once when there is only one.
    /// Called from the right-click menu entries of the file manager and from the command line.
    void installFiles(const QStringList &paths);
    /// Same, right after FUP started: waits (a few seconds at most) for phones that are known but not yet
    /// back online, so that "which phone?" is asked when there are several instead of installing on the first found.
    /// Installs on a phone linked only over Wi-Fi (no adb): the file is offered over HTTP and the phone installs it.
    void installOverWifi(Device *device, const QString &file);
    void installFilesWhenSettled(const QStringList &paths, int attempt = 0);
    /// Force stop, clear cache, clear data or uninstall an app of a connected phone ("force_stop",
    /// "clear_cache", "clear_data", "uninstall"). The destructive ones ask first.
    void phoneAppAction(const QString &deviceId, const QString &pkgId, const QString &action);
    /// A notification was clicked: opens the phone app that raised it (its window on the desktop);
    /// when that app has no launcher, the device in the control center.
    /// `key` (raw phone key of the notification) also fires what a tap on it opens on the phone,
    /// on the virtual display of that app.
    void openAppFromNotification(const QString &deviceId, const QString &pkgId,
                                 const QString &key = QString());
    /// fup://notify: reads what the notifier apps reported (macOS).
    void drainNotifierInbox();
    /// Before quitting: asks what to do with the scrcpy windows still open. False cancels the quit.
    bool confirmQuit();
    /// Launchers of every app of the current device (tray, grid menu).
    void createNativeLaunchers();
    void removeNativeLaunchers();
    /// Same for a given device (control center).
    void createLaunchersFor(const QString &deviceId);
    void removeLaunchersFor(const QString &deviceId);
    void addLauncherSlot(LauncherInfo *info, QString id);
    void launchersClearredSlot(QString);

    void loadLaunchers();
    void reloadLaunchers();
    void diconectDevice(QString id);
    void loadDevices();

    void launchersSetSlot(QSet<LauncherInfo *>, QString);

    // Message from a second FUP instance (Linux/Windows pass the fup:// URL as argv). A valid
    // fup://launch URL goes through Application::handleLaunchMessage; everything else is ignored.
    void parceReceivedMessage(quint32 instanceId, QByteArray message);

    void updateNotifStatus();

    // ---- Integration points: entries and buttons are wired already, the bodies are filled in
    // when the control center, the Home window, the tools dialog and the setup wizard exist. ----
    /// Opens the control center: the device list (main window).
    void showControlCenter();
    void openWifiPairing();
    /// Opens the devices control center (menu Devices, toolbar, tray, Ctrl+Shift+D).
    void openControlCenter();
    /// Opens Home (the per-device app launcher window) for a device (header button, tray, Ctrl+Shift+H).
    void openHome(const QString &deviceId);
    /// Opens the per-device configuration (control center, Settings panel of that device).
    /// Device header, menu Devices and toolbar call it with the current device.
    void openDeviceSettings(const QString &deviceId);
    /// Opens the tools status dialog and starts a tools check (menu Help, empty state).
    void openToolsCheck();
    /// Checks FUP updates and opens the tools status dialog (tray menu).
    void openUpdatesCheck();
    /// Opens the setup wizard on its phone page (menu Help, empty states).
    void openSetupPhone();

    /// Asks the phone for its app list again (Ctrl+R, grid context menu, empty state).
    void refreshAppList();
    /// Battery of the current phone in the header. percent < 0 hides the label (no value known).
    void setBatteryLevel(int percent, bool charging);
    /// Number of devices adb lists as "unauthorized" (the device manager does not keep them as
    /// devices). Above zero and with no device, the window asks to accept USB debugging.
    void setUnauthorizedDevices(int count);
protected slots:
    // void loadDeviceslist(QStringList);
    void connectCurrentDevice();
    void requestAction(QString action, std::function<void (QProcess *)> onAdbFinished = nullptr);
    void requestAction(QString action, QMap<QString, QString> extras, std::function<void (QProcess *)> onAdbFinished = nullptr);
    void init();
    //void updatePackages(QStringList list);


    void onAppClick(QWidget *w);
    void on_devices_currentIndexChanged(int index);

    void onUnauthorizedChanged(int count) { setUnauthorizedDevices(count); }
    void addDevice(Device *dev);
    void removeDevice(QString id);
    void appClosedSlot(Device *device, QString pkgid);
    void scrcpyFailedSlot(Device *device, QString pkgid, QString output);
private slots:
    void on_devices_activated(int index);
    void on_actionCast_main_screen_toggled(bool);
    void on_actionCast_virtual_desktop_size_screen_toggled(bool v);
    void on_actionSound_toggled(bool v);

    void on_actionClear_cache_triggered();

    void on_actionSettings_triggered();

    void on_actionExit_triggered();
    void on_actionAbout_triggered();

    void on_actionNotifications_triggered(bool checked);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void changeEvent(QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    Ui::MainWindow *ui;

    // QProcess adb;
    // QProcess logcat;
    // QProcess scrcpy;
    // AppAdder *appAdder;
    // NotificationHelper *notifHelper;
    // WrapLayout* appsLayout;

    Config config;
    QSystemTrayIcon *tray;
    QMenu *trayMenu;

    // int currentDeviceIndex = -1;
    QString currentDeviceId;
    WrapLayout* appsLayout;
    DevicesManager* devicesManager = nullptr;
    HttpServer *server;
    std::unique_ptr<NativeLauncherWriter> nativeLaunchers;

    struct PendingLaunch {
        QString deviceId;
        QString pkgId;
        QElapsedTimer age;
    };
    PendingLaunch pendingLaunch;
    // ---- Notification popups, calls and pairing status ----
    NotificationStack *stack = nullptr;
    DeviceStatusWidget *statusStrip = nullptr;
    QMap<QString, CallPopup *> callPopups;
    QMap<QString, QAction *> trayStatusActions;
    QAction *showNotificationsAction = nullptr;
    QAction *pauseNotificationsAction = nullptr;
    QAction *callPermissionsAction = nullptr;
    void setupPopupUi();
    void hookDevice(Device *dev);
    void unhookDevice(const QString &deviceId);
    void updateTrayStatus(Device *dev);
    void refreshStatusStrip();
    void refreshCallPopupNames();
    void maybePromptCallPermissions(Device *dev);
    void showCallPermissionDialog(Device *dev);
    void applyPauseState(bool paused);

    bool tryLaunch(const QString &deviceId, const QString &pkgId);
    /// Asks before a fup:// link starts an app for the first time (non-blocking dialog).
    void confirmUrlLaunch(const QString &deviceId, const QString &pkgId, const QString &label);
    bool confirmingLaunch = false;
    void retryPendingLaunch();
    /// Short message: in the status bar while the window is visible, else a tray balloon.
    void showTrayInfo(const QString &text, bool isError = false);
    void checkAppForUpdates(bool silent = false);
    void showAppUpdateCheckResult(bool ok, const QString &latestVersion = QString(),
                                 const QString &releaseUrl = QString(), bool silent = false);

    // ---- Per-app native launchers and context menus ----
    void showAppContextMenu(QToolButton *btn, const QPoint &globalPos);
    void showGridContextMenu(const QPoint &pos);
    bool launcherSpecFor(Device *device, const QString &pkgId, NativeLauncherSpec *spec) const;
    void addAppLauncher(const QString &deviceId, const QString &pkgId);
    void removeAppLauncher(const QString &deviceId, const QString &pkgId);
    void updateLauncherMark(QToolButton *btn);
    void refreshLauncherMarks();
    void showGridMenuAt(const QPoint &globalPos);
    void copyAppLink(const QString &deviceId, const QString &pkgId);
    /// Whether the app is pinned in Home. Integration point: Home is not wired yet.
    bool isPinnedToHome(const QString &deviceId, const QString &pkgId) const;
    /// Pins or unpins an app in the Home of the device (LaunchpadSettings) and refreshes an open Home.
    void applyHomePin(const QString &deviceId, const QString &pkgId, bool pin);

    // ---- Device profiles, control center and Home windows ----
    DeviceProfiles *profiles = nullptr;
    OtpRulesUpdater *otpRules = nullptr;
    BrandLogos *brandLogos = nullptr;
    MacNotifications *macNotifications = nullptr;
    struct NativeEntry {
        QPointer<Device> device;
        NotificationHelper::Entry entry;
    };
    QHash<QString, NativeEntry> nativeEntries;
    /// The phone the control center should show: the one chosen in this run, else the one the user
    /// looked at last time (when it is still known), else the current one.
    QString preferredDeviceId() const;
    QString notificationAppLabel(Device *device, const QString &pkgId) const;
    // Last notification shown as a tray message: QSystemTrayIcon::messageClicked does not say which.
    QString lastTrayDevice, lastTrayPkg, lastTrayKey;
    // Notifier apps macOS does not let post (permission off): told once per run, click opens their settings.
    QSet<QString> deniedNotifierApps;
    QString lastDeniedBundle;
    QElapsedTimer lastDeniedAge;
    QElapsedTimer lastTrayAge;
    static QString notificationKeyFrom(const QString &deviceId, const QString &identity);
    void openNotificationContent(Device *device, const QString &pkgId, const QString &key);
    void deliverNative(Device *device, const NotificationHelper::Entry &entry);
    /// Copies a fresh, unambiguous OTP code when the effective setting allows it.
    void autoCopyOtp(Device *dev, const NotificationHelper::Entry &entry, bool isUpdate);
    QHash<QString, QString> otpCopied;  ///< identity -> last auto-copied code (memory only)
    QPointer<DeviceCenter> deviceCenter;
    QHash<QString, QPointer<LaunchpadWindow>> launchpads;
    QSet<QString> migratedDevices;    ///< devices whose legacy launchers were already migrated this session
    QSet<QString> helloSeen;          ///< devices whose phone app said hello this session
    QHash<QString, QString> nativeNames;  ///< last name given to the native launcher writer
    QString deviceDisplayName(const QString &deviceId) const;
    brand_catalog::Brand deviceBrand(const QString &deviceId) const;
    QPixmap deviceIcon(const QString &deviceId, int size, qreal dpr) const;
    QImage wallpaperImage(const QString &deviceId) const;
    void requestBrand(const QString &deviceId) const;
    DeviceInfoSnapshot deviceSnapshot(const QString &deviceId) const;
    QList<DeviceInfoSnapshot> allSnapshots() const;
    void refreshCenterDevice(const QString &deviceId);
    void refreshCenterAll();
    // ---- Control center (main window): device list and per-device tabs ----
    void buildCenterPages(QWidget *parent);
    void rebuildDeviceList();
    void rebuildDeviceList(QList<DeviceInfoSnapshot> snaps);
    void updateCenterRow(QListWidgetItem *item);
    void updateCenterRow(QListWidgetItem *item, const DeviceInfoSnapshot &snapshot);
    void refreshMainCenterCard(const QString &deviceId);
    void showListPage();
    void enterDevice(const QString &deviceId);
    void refreshDeviceView();
    void refreshDeviceView(const QString &id, const DeviceInfoSnapshot &snapshot);
    void commitDeviceName();
    void confirmForgetDevice(const QString &deviceId);
    void onProfileChanged(const QString &deviceId);
    void refreshDeviceNames();
    QString homeIconFile(const QString &deviceId) const;
    /// Finder icons of the launcher folders (root glyph + device icon); no-op off macOS.
    void applyFolderIcons(const QString &deviceId);
    void prepareNativeNames(const QString &deviceId);
    void addHomeLauncher(const QString &deviceId);
    void removeHomeLauncher(const QString &deviceId);
    /// Same action for the header button, the Devices menu, the card menu and the Home window.
    void toggleHomeLauncher(const QString &deviceId);
    /// Folder or bundle of the device's Home launcher; empty when unknown.
    QString homeLauncherLocation(const QString &deviceId) const;
    /// Says where the launcher is (non-blocking), with Show in the file manager and, on macOS,
    /// Pin to Dock (only after a second explicit confirmation).
    void showHomeLauncherCreated(const QString &deviceId, const QString &name);
    void revealInFileManager(const QString &path);
    void confirmPinToDock(const QString &bundlePath, const QString &name);
    /// Updates the header button, the Devices menu item and an open Home for this device.
    void refreshHomeLauncherUi(const QString &deviceId);
    void forgetDevice(const QString &deviceId);
    void reconnectDevice(const QString &deviceId);
    /// Opens the adb Wi-Fi linker (connect, QR or code) for a phone that has no adb.
    void openAdbWifiLinker(const QString &deviceId);
    /// Tries `adb connect` to a phone linked only over FUP Wi-Fi; `force` skips the retry backoff.
    void tryAdbWifi(const QString &deviceId, bool force);
    void autoAdbWifiTick();
    void rememberAdbWifiPort(const QString &deviceId, const QString &target);
    void ensureDeviceCenter();
    LaunchpadWindow *ensureLaunchpad(const QString &deviceId);
    void fillLaunchpad(const QString &deviceId);
    void refreshLaunchpadIdentity(const QString &deviceId);
    void configureHome(const QString &deviceId);
    void launchFromHome(const QString &deviceId, const QString &pkgId);

    // ---- Main window layout: header, search, grid and empty states ----
    enum class MainState { Grid, Tools, ToolsFix, NoDevice, Unauthorized, Offline, Loading, NoApps, NoResults };
    void buildMainUi();
    void buildEmptyPage();
    void buildActions();
    void refreshThemedIcons();
    void refreshToolsState();
    void scheduleStateRefresh();
    void updateMainState();
    void applyEmptyState(MainState state, const QString &query);
    void applyFilter();
    void restartAppsWait();
    QList<AppButton *> visibleAppButtons() const;
    void setCurrentAppButton(AppButton *button, bool takeFocus);
    void moveAppFocus(AppButton *from, int key);
    bool handleAppKey(AppButton *button, QKeyEvent *event);
    void focusSearch();

    // ---- macOS chrome: native toolbar, unified title bar, system menus (all no-ops elsewhere) ----
    /// Builds the NSToolbar from the existing actions, makes the title bar unified and registers the
    /// Window / Help menus. Safe to call once, before the first show.
    void setupMacChrome();
    /// Builds the native description of one toolbar button from its QAction (state, texts, symbol).
    QList<mac_effects::ToolbarItem> macToolbarItems() const;
    void syncMacToolbarItem(QAction *action);
    /// Keeps Qt content below the (full-size content) title bar and toolbar.
    void applyMacInset();
    void registerMacMenus();
    /// Window title: name of the selected device, or "FUP".
    void updateWindowTitle();
    QHash<QString, QAction *> macToolbarActions;  ///< toolbar button id -> action
    QPointer<QMenu> macWindowMenu;
    QVBoxLayout *sidebarLayout = nullptr;
    QVBoxLayout *detailPaneLayout = nullptr;
    bool macChromeReady = false;
    int macTitleInset = 0;

    // ---- Control center (main window): device sidebar and device detail pane ----
    QWidget *centerRoot = nullptr;
    QStackedWidget *viewHost = nullptr;
    QWidget *viewPlaceholder = nullptr;
    QListWidget *centerList = nullptr;
    QWidget *centerEmpty = nullptr;
    QWidget *devicePage = nullptr;
    DeviceHeaderSurface *viewHeader = nullptr;
    QLabel *viewIcon = nullptr;
    FupLabel *viewName = nullptr;
    FupLabel *viewId = nullptr;
    FupBadge *viewState = nullptr;
    FupBadge *viewTransport = nullptr;
    FupButton *viewReconnect = nullptr;
    QAction *actionHomeLauncher = nullptr;
    QAction *actionPair = nullptr;
    QAction *actionEmulator = nullptr;      // Start / Stop of an emulator
    QAction *actionEmulatorAlt = nullptr;   // menu only: start without window / kill
    FupLabel *listSummary = nullptr;
    DeviceSettingsPanel *devicePanel = nullptr;
    QLineEdit *deviceNameEdit = nullptr;
    QLabel *deviceModelValue = nullptr;
    QLabel *deviceConnValue = nullptr;
    QLabel *deviceIdValue = nullptr;
    QPushButton *devicePairButton = nullptr;
    QString boundDeviceId;

    QWidget *headerWidget = nullptr;
    QLabel *batteryLabel = nullptr;
    QLineEdit *searchEdit = nullptr;
    QAction *searchIconAction = nullptr;
    QStackedWidget *pages = nullptr;
    QLabel *footerCount = nullptr;
    QTimer filterTimer;
    QTimer appsWaitTimer;
    QElapsedTimer appsWait;
    QPointer<AppButton> currentApp;
    bool stateRefreshQueued = false;
    bool quitting = false;
    bool firstShowHandled = false;
    bool toolsReady = true;
    // Install queue: one file at a time, so the phone's package installer is never flooded.
    struct InstallJob { QPointer<Device> device; QString file; int rowId = 0; };
    ApkInstaller *apkInstaller = nullptr;
    PhoneAppActions *phoneActions = nullptr;
    void runPhoneAppAction(Device *device, const QString &pkgId, const QString &label, PhoneAppActions::Action action);
    QList<InstallJob> installQueue;
    bool installRunning = false;
    int installRowId = 0;   // row of the progress window that belongs to the file being installed
    InstallProgressDialog *installProgress = nullptr;
    QList<Device *> installTargets() const;
    void enqueueInstall(Device *device, const QStringList &files);
    void startNextInstall();
    void notifyInstall(const QString &title, const QString &body, bool error);
    void onInstallFinished(const ApkInstaller::Result &result);
    bool toolsMismatch = false;
    bool appMenuOpen = false;
    bool appListRefreshPending = false;
    QString loadedLaunchersDeviceId;
    QString pendingLaunchersDeviceId;
    int unauthorizedDevices = 0;
    int lastStateKey = -1;
    MainState lastState = MainState::Grid;

    QAction *actionControlCenter = nullptr;
    QAction *actionHome = nullptr;
    // Whole-device housekeeping in the toolbar: clear caches, empty /data/local/tmp, wipe an emulator.
    QAction *actionClearCache = nullptr;
    QAction *actionClearTmp = nullptr;
    QAction *actionWipe = nullptr;
    QAction *actionReboot = nullptr;
    struct AutoAdb {
        QPointer<AdbWifiConnector> run;
        QDateTime next;      ///< earliest next automatic attempt
        int failures = 0;
    };
    QHash<QString, AutoAdb> autoAdb;
    QTimer *autoAdbTimer = nullptr;
    DeviceMaintenance *maintenance = nullptr;
    void runMaintenance(DeviceMaintenance::Action action);
    void warnIfLocked(Device *device, const QString &appLabel);
    void withLockState(Device *device, std::function<void(bool)> done);
    DeviceMaintenance *maintenanceService();
    void emulatorPower(bool alternate);
    void refreshDeviceActions(const QString &id, const DeviceInfoSnapshot &s);
    void rememberAvdName(const QString &id);
    bool emulatorToggleBusy = false;
    QString avdQueryId;
    void refreshMaintenanceActions();
    /// Device actions stay disabled until the phone answered a check after it was selected (or came back).
    bool deviceVerified(Device *dev);
    QString verifiedDeviceId;
    QString verifyingDeviceId;
    QAction *actionCheckTools = nullptr;
    QAction *actionSetupPhone = nullptr;
    QAction *trayShowAction = nullptr;
    QNetworkAccessManager *appUpdateNetwork = nullptr;
    QString appUpdateReleaseUrl;
    bool appUpdateCheckRunning = false;

    // Empty-state page (one widget, content swapped per state)
    QWidget *emptyRoot = nullptr;
    QLabel *emptyGlyph = nullptr;
    QLabel *emptyTitle = nullptr;
    QLabel *emptyBody = nullptr;
    QProgressBar *emptyBusy = nullptr;
    FupButton *emptyPrimary = nullptr;
    FupButton *emptySecondary = nullptr;

signals:
    void deviceDisconected(QString);
    void reloadDevices();
    /// "Pin to Home" / "Remove from Home" in the app menu. Nothing listens until Home exists.
    void homePinRequested(QString deviceId, QString pkgId, bool pin);
};




#endif // MAINWINDOW_H
