#include "mainwindow.h"
#include "app_settings_dialog.h"
#include "package_share.h"
#include "native_dialogs.h"
#include "wifi_pairing.h"
#include "qrcodegen.hpp"
#include "adb_wifi_dialog.h"
#include "otp_rules_updater.h"
#include <QPainter>
#include <QCheckBox>
#include <QDialog>
#include <QVBoxLayout>
#include "mac_effects.h"
#include "mac_material.h"
#include "ui/fup_badge.h"
#include "ui/fup_button.h"
#include "ui/fup_label.h"
#include "ui/fup_shadow.h"
#include "ui/fup_theme.h"
#include <QCloseEvent>
#include <QShowEvent>
#include <QPushButton>
#include "ui_mainwindow.h"
#include "Defs.h"
#include "configdialog.h"
#include "modal_guard.h"
#include "device_picker.h"
#include "call_permission_dialog.h"
#include "popup_style.h"
#include "application.h"
#include "tools_manager.h"
#include "device_center.h"
#include "device_settings_panel.h"
#include "brand_logos.h"
#include <QPainterPath>
#include <QListWidget>
#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include "launchpad_window.h"
#include "launchpad_settings.h"
#include "launchpad_settings_dialog.h"
#include "onboarding_dialog.h"

#include <QFileInfo>
#include <QDir>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QStandardPaths>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QMap>
#include <QStringList>
#include <QToolButton>
#include <QToolBar>
#include <QMenu>
#include "ui/fup_icon.h"
#include <QMenuBar>
#include <QInputDialog>
#include <QCheckBox>
#include <QMessageBox>
#include <QApplication>
#include <QDesktopServices>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QUrl>
#include <QSignalBlocker>
#include <QScopeGuard>
#include <QScreen>
#include <QTimer>
#include <QClipboard>
#include <QPainter>
#include <QPixmap>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QStackedWidget>
#include <QStatusBar>
#include <QShortcut>
#include <QKeyEvent>
#include <QAccessible>
#include <QStylePainter>
#include <QStyleOptionToolButton>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QProcess>
#include "dock_pin.h"

namespace {

/// "usb" or "tcp" from the adb serial: network devices are listed as host:port or as a
/// wireless-debugging mDNS name.
QString transportOf(const QString &serial) {
    if (serial.contains(QLatin1Char(':')) || serial.contains(QLatin1String("_adb-tls-")))
        return QStringLiteral("tcp");
    return QStringLiteral("usb");
}

/// "usb", "tcp" (adb over Wi-Fi) or "link" (only the FUP Wi-Fi link, no adb). The id of a device is
/// not its adb serial: the transport is read from the serial adb really uses.
QString transportOfDevice(const Device *dev) {
    if (dev == nullptr)
        return QString();
    return dev->isRemote() ? QStringLiteral("link") : transportOf(dev->adbSerial());
}

QString appDataDir() {
    const QString override = qEnvironmentVariable("FUP_DATA_DIR");
    if (QDir::isAbsolutePath(override) && !override.contains(QStringLiteral("..")))
        return override;
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}


// Design sizes (logical pixels), see docs/design_desktop_ui.md section 4.2.
constexpr int kCellSize = 88;
constexpr int kAppIconPx = 48;
constexpr int kCellGap = 8;
constexpr int kBadgeDiameter = 14;
constexpr int kCellInset = 6;          // 2 px border + 4 px padding of the button style
constexpr int kLoadingGraceMs = 15000;
constexpr int kFilterDelayMs = 80;
constexpr int kMessageMs = 4000;
constexpr int kErrorMessageMs = 8000;

bool isDarkTheme() {
    QPalette palette = qApp->palette();
    QColor backgroundColor = palette.color(QPalette::Window);
    int brightness = qGray(backgroundColor.rgb());
    return brightness < 128;
}

QPixmap newGlyphCanvas(int size, qreal dpr) {
    QPixmap px(QSize(size, size) * dpr);
    px.setDevicePixelRatio(dpr);
    px.fill(Qt::transparent);
    return px;
}

QPixmap searchGlyph(const QColor &color, int size, qreal dpr) {
    QPixmap px = newGlyphCanvas(size, dpr);
    QPainter p(&px);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal s = size;
    p.setPen(QPen(color, qMax<qreal>(1.4, s / 11), Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QRectF(s * 0.12, s * 0.12, s * 0.5, s * 0.5));
    p.drawLine(QPointF(s * 0.58, s * 0.58), QPointF(s * 0.86, s * 0.86));
    return px;
}

QPixmap gridGlyph(const QColor &color, int size, qreal dpr) {
    QPixmap px = newGlyphCanvas(size, dpr);
    QPainter p(&px);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal s = size;
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 3; ++col)
            p.drawRoundedRect(QRectF(s * (0.14 + 0.29 * col), s * (0.14 + 0.29 * row), s * 0.21, s * 0.21),
                              s * 0.05, s * 0.05);
    return px;
}

/// Icon that stays sharp at the usual toolbar and menu sizes (the app does not enable the
/// high-DPI pixmap mode, so several sizes are provided instead of one device-pixel-ratio pixmap).
QIcon iconFromGlyph(QPixmap (*draw)(const QColor &, int, qreal), const QColor &color) {
    QIcon icon;
    for (const int size : {16, 24, 32, 48, 64})
        icon.addPixmap(draw(color, size, 1.0));
    return icon;
}

QPixmap phoneGlyph(const QColor &color, int size, qreal dpr) {
    return popup_style::glyph(popup_style::Glyph::Phone, color, size, dpr);
}

} // namespace

/// One app of the grid. Paints its own icon, badge and elided label so the picture is sharp
/// at any device pixel ratio and the text never overflows the fixed cell.
class AppButton : public QToolButton
{
public:
    explicit AppButton(QWidget *parent = nullptr) : QToolButton(parent)
    {
        setObjectName(QStringLiteral("appButton"));
        setFixedSize(kCellSize, kCellSize);
        setAutoRaise(false);
        // Only the "current" button of the grid takes Tab focus (see MainWindow::setCurrentAppButton).
        setFocusPolicy(Qt::NoFocus);
    }

    void setLabel(const QString &text) { label = text; update(); }
    const QString &labelText() const { return label; }
    void setIconFile(const QString &path) { source = QPixmap(path); scaled = QPixmap(); update(); }
    void setMarked(bool value) { if (marked != value) { marked = value; update(); } }
    bool filterMatch = true;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QStylePainter p(this);
        QStyleOptionToolButton opt;
        initStyleOption(&opt);
        opt.text.clear();
        opt.icon = QIcon();
        opt.features = QStyleOptionToolButton::None;
        opt.toolButtonStyle = Qt::ToolButtonIconOnly;
        p.drawComplexControl(QStyle::CC_ToolButton, opt);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);

        const qreal dpr = devicePixelRatioF();
        const int iconX = (width() - kAppIconPx) / 2;
        const int iconY = kCellInset + 2;
        if (!source.isNull()) {
            if (scaled.isNull() || scaledDpr != dpr) {
                scaled = source.scaled(QSize(kAppIconPx, kAppIconPx) * dpr, Qt::KeepAspectRatio,
                                       Qt::SmoothTransformation);
                scaled.setDevicePixelRatio(dpr);
                scaledDpr = dpr;
            }
            const QSizeF logical = QSizeF(scaled.size()) / dpr;
            p.drawPixmap(QPointF(iconX + (kAppIconPx - logical.width()) / 2,
                                 iconY + (kAppIconPx - logical.height()) / 2), scaled);
        } else {
            p.drawPixmap(iconX, iconY, popup_style::avatar(label, palette(), kAppIconPx, dpr));
        }

        if (marked) {
            // Badge: a disc in the window color with the link glyph, bottom right of the icon.
            const QRectF disc(iconX + kAppIconPx - kBadgeDiameter + 3, iconY + kAppIconPx - kBadgeDiameter + 3,
                              kBadgeDiameter, kBadgeDiameter);
            p.setPen(QPen(palette().color(QPalette::Mid), 1));
            p.setBrush(palette().color(QPalette::Window));
            p.drawEllipse(disc);
            const int glyphSize = kBadgeDiameter - 4;
            p.drawPixmap(QPointF(disc.x() + 2, disc.y() + 2),
                         popup_style::glyph(popup_style::Glyph::Link, palette().color(QPalette::WindowText),
                                            glyphSize, dpr));
        }

        const int textTop = iconY + kAppIconPx + 4;
        const QRect textRect(kCellInset, textTop, width() - 2 * kCellInset, height() - textTop - 2);
        p.setPen(isDown() ? palette().color(QPalette::HighlightedText) : palette().color(QPalette::WindowText));
        // Plain text: drawText does not read '&' as a mnemonic unless asked to.
        p.drawText(textRect, Qt::AlignHCenter | Qt::AlignTop | Qt::TextSingleLine,
                   fontMetrics().elidedText(label, Qt::ElideRight, textRect.width()));
    }

private:
    QString label;
    QPixmap source;
    QPixmap scaled;
    qreal scaledDpr = 0;
    bool marked = false;
};

namespace {

AppButton *appAt(const QLayout *layout, int index) {
    QLayoutItem *item = layout->itemAt(index);
    return item != nullptr ? dynamic_cast<AppButton *>(item->widget()) : nullptr;
}

} // namespace

namespace {
constexpr int kSidebarWidth = 320;
}

MainWindow::MainWindow(QSystemTrayIcon *t, QMenu *trayMenu, HttpServer *server, QWidget *parent)    :
    QMainWindow(parent),
    ui(new Ui::MainWindow),
    tray(t),
    trayMenu(trayMenu),
    appsLayout(new WrapLayout(0, kCellGap, kCellGap)),
    server(server)
{
    ui->setupUi(this);
#ifdef Q_OS_MACOS
    // The sidebar shows the desktop through a native vibrancy view (MacMaterial). That needs a
    // translucent window BEFORE its first show(); every other area paints its own opaque fill.
    setAttribute(Qt::WA_TranslucentBackground);
#endif
    // The .ui file carries the placeholder "MainWindow"; the product name is not translated.
    setWindowTitle(QStringLiteral("FUP"));
    buildActions();
    buildMainUi();
    setupMacChrome();
    // Right click on the empty background of the app grid.
    ui->scrollAreaWidgetContents->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->scrollAreaWidgetContents, &QWidget::customContextMenuRequested, this,
            [this](const QPoint &p) { showGridMenuAt(ui->scrollAreaWidgetContents->mapToGlobal(p)); });
    init();
    connect(this, &MainWindow::reloadDevices, this, &MainWindow::loadDevices);
    refreshThemedIcons();

    //getAppList();
    requestAction(Defs::KEY_GET_LAUNCHERS);

    ui->appListLayout->insertLayout(0, appsLayout);

    restartAppsWait();
    appsWaitTimer.setSingleShot(true);
    connect(&appsWaitTimer, &QTimer::timeout, this, &MainWindow::scheduleStateRefresh);
    // Tool state: asked once after construction (it may start a version check) and on every change.
    connect(&ToolsManager::instance(), &ToolsManager::statusChanged, this, &MainWindow::refreshToolsState);
    QTimer::singleShot(0, this, &MainWindow::refreshToolsState);
    scheduleStateRefresh();
}

MainWindow::~MainWindow()
{
    // Popups are parentless top-level windows: close them while the stack is still alive.
    qDeleteAll(callPopups);
    callPopups.clear();
    // Home windows and the control center are parentless top-level windows owned here.
    for (const QPointer<LaunchpadWindow> &window : qAsConst(launchpads))
        delete window.data();
    launchpads.clear();
    delete deviceCenter.data();
    delete ui;
    delete devicesManager;
    tray->hide();
}

void MainWindow::init(){
    profiles = new DeviceProfiles(this);
    // OTP detection rules: built-in ones first, a newer published set when there is one.
    otpRules = new OtpRulesUpdater(&config, this);
    otpRules->start();
    // Cards of older builds that listed one phone under its network adb serial (ip:port, mDNS name).
    for (const QString &known : profiles->knownDeviceIds()) {
        if (DevicesManager::isNetworkSerial(known))
            profiles->forget(known);
    }
    brandLogos = new BrandLogos(this);
    connect(brandLogos, &BrandLogos::logoChanged, this, [this](const QString &) {
        if (centerList != nullptr)
            rebuildDeviceList();
        refreshDeviceView();
        for (const QString &id : launchpads.keys())
            refreshLaunchpadIdentity(id);
    });
    connect(profiles, &DeviceProfiles::profileChanged, this, &MainWindow::onProfileChanged);
    connect(profiles, &DeviceProfiles::knownDevicesChanged, this, [this]() {
        refreshCenterAll();
        refreshDeviceNames();
    });
    connect(this, &MainWindow::homePinRequested, this, &MainWindow::applyHomePin);
#ifdef Q_OS_MACOS
    if (MacNotifications::isSupported()) {
        macNotifications = new MacNotifications(this);
        macNotifications->setSoundEnabled(config.uiSetting(QStringLiteral("ui/notificationSound"), true).toBool());
        int notifierGeneration = config.uiSetting(QStringLiteral("notifier/generation"), 0).toInt();
        bool notifierGenerationBumped = false;
        if (!config.uiSetting(QStringLiteral("notifier/soundAuth"), false).toBool()) {
            // One time: the notifier apps were first authorized without the sound option, and macOS
            // only asks again for a new app. A new generation makes them new apps (see mac_notifier.md).
            config.setUiSetting(QStringLiteral("notifier/soundAuth"), true);
            config.setUiSetting(QStringLiteral("notifier/generation"), ++notifierGeneration);
            notifierGenerationBumped = true;
        }
        if (notifierGenerationBumped)
            macNotifications->resetNotifierApps(notifierGeneration);   // also deletes the old apps
        else
            macNotifications->setNotifierGeneration(notifierGeneration);
        ConfigDialog::NotificationHooks hooks;
        hooks.status = [this](std::function<void(int, bool)> done) {
            if (macNotifications == nullptr) {
                done(2, false);
                return;
            }
            macNotifications->refreshPermission([this, done](MacNotifications::Permission p) {
                done(p == MacNotifications::Permission::Allowed ? 1
                     : p == MacNotifications::Permission::NotDetermined ? 0 : 2,
                     macNotifications != nullptr && macNotifications->soundAllowed());
            });
        };
        hooks.request = [this](std::function<void(bool)> done) {
            if (macNotifications == nullptr) {
                done(false);
                return;
            }
            macNotifications->requestAuthorization(done);
        };
        hooks.resetApps = [this]() {
            const int next = config.uiSetting(QStringLiteral("notifier/generation"), 0).toInt() + 1;
            config.setUiSetting(QStringLiteral("notifier/generation"), next);
            if (macNotifications != nullptr)
                macNotifications->resetNotifierApps(next);
            deniedNotifierApps.clear();
        };
        ConfigDialog::setNotificationHooks(hooks);
        connect(macNotifications, &MacNotifications::notifierDenied, this,
                [this](const QString &label, const QString &bundleId) {
            // Once per app and run: the notifications of that phone app are being dropped.
            if (deniedNotifierApps.contains(bundleId))
                return;
            deniedNotifierApps.insert(bundleId);
            lastDeniedBundle = bundleId;
            lastDeniedAge.start();
            if (tray != nullptr)
                tray->showMessage(QStringLiteral("FUP"),
                                  tr("Notifications of %1 are turned off in macOS. Click here to turn them on.",
                                     "notif.app.denied").arg(label.isEmpty() ? tr("a phone app", "notif.app.unknown") : label),
                                  QSystemTrayIcon::Warning, 10000);
        });
        OnboardingDialog::setNotificationRequester([this](std::function<void(bool)> done) {
            if (macNotifications == nullptr) {
                done(false);
                return;
            }
            macNotifications->requestAuthorization(done);
        });
        connect(macNotifications, &MacNotifications::actionReceived, this,
                [this](const QString &identity, int index, const QString &reply) {
            const auto it = nativeEntries.constFind(identity);
            if (it == nativeEntries.constEnd())
                return;
            QPointer<Device> dev = it->device;
            const NotificationHelper::Entry entry = it->entry;
            if (index == NotificationHelper::kOtpCopyActionIndex) {
                // Local action: only the code goes to the clipboard; the phone is not involved.
                QGuiApplication::clipboard()->setText(entry.otp.code);
                macNotifications->remove(identity);
                nativeEntries.remove(identity);
                return;
            }
            if (dev.isNull())
                return;
            for (const NotificationHelper::Action &a : entry.actions) {
                if (a.index == index && a.hasReply && reply.trimmed().isEmpty())
                    return;
            }
            const QString deviceName = deviceDisplayName(dev->id());
            dev->notificationAction(entry.key, index, reply.trimmed(), entry.postTime,
                                    [this, identity, deviceName](const Device::CommandResult &result) {
                if (macNotifications != nullptr)
                    macNotifications->remove(identity);
                nativeEntries.remove(identity);
                if (result.ok)
                    return;
                const QString body = tr("Could not send the reply to %1. Open FUP to try again.",
                                        "mac.notif.reply_failed").arg(deviceName);
                if (macNotifications->permission() == MacNotifications::Permission::Allowed) {
                    macNotifications->post(QStringLiteral("fup.error.") + identity + QLatin1Char('.')
                                               + QString::number(QDateTime::currentMSecsSinceEpoch()),
                                           QStringLiteral("FUP"), deviceName, body, QString(),
                                           0, QStringLiteral(":/imgs/tray/tray_dark"), {});
                } else if (tray != nullptr) {
                    tray->showMessage(QStringLiteral("FUP"), body, QSystemTrayIcon::Warning, 8000);
                }
            });
        });
        connect(macNotifications, &MacNotifications::dismissed, this,
                [this](const QString &identity) {
            const auto it = nativeEntries.constFind(identity);
            if (it == nativeEntries.constEnd())
                return;
            const QPointer<Device> dev = it->device;
            const NotificationHelper::Entry entry = it->entry;
            nativeEntries.remove(identity);
            if (dev.isNull() || !dev->commandChannelUp() || entry.key.isEmpty())
                return;
            dev->dismissNotification(entry.key, [](const Device::CommandResult &result) {
                if (!result.ok && result.error != QLatin1String("not_dismissable")
                    && result.error != QLatin1String("not_found"))
                    qWarning() << "dismiss failed:" << result.error;
            });
        });
        connect(macNotifications, &MacNotifications::activated, this,
                [this](const QString &identity) {
            const auto it = nativeEntries.constFind(identity);
            if (it == nativeEntries.constEnd())
                return;
            const QPointer<Device> dev = it->device;
            openAppFromNotification(dev.isNull() ? QString() : dev->id(), it->entry.pkgId, it->entry.key);
        });
        connect(macNotifications, &MacNotifications::appActivated, this,
                [this](const QString &deviceId, const QString &pkgId, const QString &identity) {
            // The notification may be gone from memory (FUP restarted): the identity still carries the key.
            const auto it = nativeEntries.constFind(identity);
            const QString key = it != nativeEntries.constEnd() ? it->entry.key : notificationKeyFrom(deviceId, identity);
            openAppFromNotification(deviceId, pkgId, key);
        });
        // Responses left by the notifier apps while FUP was not running.
        QTimer::singleShot(2000, this, &MainWindow::drainNotifierInbox);
        connect(macNotifications, &MacNotifications::deliveryFailed, this,
                [this](const QString &identity) {
            const auto it = nativeEntries.constFind(identity);
            if (it == nativeEntries.constEnd())
                return;
            const QPointer<Device> dev = it->device;
            NotificationHelper::Entry entry = it->entry;
            nativeEntries.remove(identity);
            if (dev.isNull())
                return;
            // In system-notification mode this is not a fallback to a custom desktop card.
            // Keep it quiet and leave the notification in the macOS permission/settings state.
            entry.native = false;
            if (tray != nullptr && macNotifications != nullptr
                    && macNotifications->permission() == MacNotifications::Permission::Denied) {
                // No custom popup: the tray menu remains the only app-owned fallback.
                tray->setToolTip(tr("Notifications are disabled. Open FUP Settings to review macOS permissions.",
                                     "notif.permission.tooltip"));
            }
        });
    }
#endif
    // Tray menu, top to bottom (design 3.3). The status row of each phone is inserted above
    // "Show launcher" by updateTrayStatus().
    trayShowAction = trayMenu->addAction(tr("Show launcher", "tray.show"), this, [this]() {
        openControlCenter();
    });
    trayMenu->addAction(tr("Control center...", "cc.menu"), this, &MainWindow::openControlCenter);
    trayMenu->addAction(tr("Pair a phone over Wi-Fi...", "wifi.menu"), this, &MainWindow::openWifiPairing);
    trayMenu->addSeparator();
    // Notification items (added by setupPopupUi, followed by their own separator).
    setupPopupUi();
    // Explicit and off by default: nothing is written to the user's applications folder
    // until one of these is chosen.
    nativeLaunchers = NativeLauncherWriter::create();
    if (nativeLaunchers->isSupported()) {
    }
    trayMenu->addAction(tr("Check for updates", "tray.check_updates"), this, &MainWindow::openUpdatesCheck);
#ifndef Q_OS_MAC
    // On macOS the application menu already carries Settings.
    trayMenu->addAction(tr("Settings...", "tray.settings"), this,
                        [this]() { ui->actionSettings->trigger(); });
#endif
    trayMenu->addSeparator();
    // Rescue: a dialog hidden behind other windows blocks the rest of FUP; this menu still works.
    trayMenu->addAction(tr("Bring dialogs to front", "tray.bring_dialogs"), this, []() { ModalGuard::raiseModal(); });
    trayMenu->addAction(tr("Quit", "tray.quit"), this, [this]() {
        if (confirmQuit())
            qApp->quit();
    });

    // Only an anchor for the per-phone status rows; the menu itself holds global actions.
    trayShowAction->setVisible(false);
    connect(tray, &QSystemTrayIcon::activated, this, [](QSystemTrayIcon::ActivationReason) { ModalGuard::raiseModal(); });
    connect(tray, &QSystemTrayIcon::messageClicked, this, [this]() {
        if (appUpdateReleaseUrl.isEmpty()) {
            if (lastDeniedAge.isValid() && lastDeniedAge.elapsed() < 30000 && !lastDeniedBundle.isEmpty()) {
                // "Notifications of <app> are turned off": show that app in System Settings.
                mac_effects::openNotificationSettings(lastDeniedBundle);
                lastDeniedBundle.clear();
                return;
            }
            // A phone notification shown as a tray message: open its app (only a recent one).
            if (lastTrayAge.isValid() && lastTrayAge.elapsed() < 60000 && !lastTrayPkg.isEmpty())
                openAppFromNotification(lastTrayDevice, lastTrayPkg, lastTrayKey);
            return;
        }
        QDesktopServices::openUrl(QUrl(appUpdateReleaseUrl));
        appUpdateReleaseUrl.clear();
    });

    devicesManager = new DevicesManager(&config, tray, this);
    server->setManager(devicesManager);
    connect(devicesManager, &DevicesManager::deviceAdded, this, &MainWindow::addDevice);
    connect(devicesManager, &DevicesManager::deviceUpdated, this, &MainWindow::addDevice);
    connect(devicesManager, &DevicesManager::deviceRemoved, this, &MainWindow::removeDevice);
    connect(devicesManager, &DevicesManager::unauthorizedChanged, this, &MainWindow::onUnauthorizedChanged);
    connect(devicesManager, &DevicesManager::deviceDisconected,
            this, &MainWindow::diconectDevice, Qt::UniqueConnection);
    connect(devicesManager, &DevicesManager::appClosed,
            this, &MainWindow::appClosedSlot, Qt::UniqueConnection);
    connect(devicesManager, &DevicesManager::scrcpyFailed,
            this, &MainWindow::scrcpyFailedSlot, Qt::UniqueConnection);

    connect(devicesManager, &DevicesManager::addLauncher, this, &MainWindow::addLauncherSlot);
    connect(devicesManager, &DevicesManager::launchersClearred, this, &MainWindow::launchersClearredSlot);
    connect(devicesManager, &DevicesManager::launchersSet, this, &MainWindow::launchersSetSlot);


    connect(devicesManager, &DevicesManager::lanEnabledChanged, server, &HttpServer::setLan);
    // Phones paired over Wi-Fi are restored before these connections exist.
    for (Device *dev : devicesManager->allDevices())
        addDevice(dev);

    loadDevices();
}

void MainWindow::loadDevices(){
    devicesManager->load();
}

void MainWindow::addDevice(Device* dev){
    if (dev == nullptr)
        return;
    const QString deviceId = dev->id();
    // A phone that connects over adb also gets the Wi-Fi link, so it keeps working without the cable.
    if (!dev->isRemote() && !devicesManager->lanEnabled())
        devicesManager->setLanEnabled(true);
    const auto refresh = qScopeGuard([this, deviceId] {
        scheduleStateRefresh();
        refreshCenterDevice(deviceId);
        refreshLaunchpadIdentity(deviceId);
    });
    // Remember the phone (name hint, transport, last seen) before anything shows its name.
    profiles->noteSeen(deviceId, dev->model(), transportOfDevice(dev));
    if (autoAdbTimer == nullptr) {
        // Phones kept only by the FUP Wi-Fi link: adb over Wi-Fi is tried now and then (see tryAdbWifi).
        autoAdbTimer = new QTimer(this);
        autoAdbTimer->setInterval(15000);
        connect(autoAdbTimer, &QTimer::timeout, this, &MainWindow::autoAdbWifiTick);
        autoAdbTimer->start();
    }
    // A phone without adb cannot be paired again from here: it needs a new code (Wi-Fi pairing).
    connect(dev, &Device::networkPairingNeeded, this, [this](const QString &) {
        showTrayInfo(tr("This phone has no adb. Pair it again with a new code from the phone.", "pair.network"));
        openWifiPairing();
    });
    connect(dev, &Device::identityChanged, this, [this, deviceId, dev]() {
        if (!dev->deviceName().isEmpty())
            profiles->setPhoneName(deviceId, dev->deviceName());
        const QString hint = !dev->marketName().isEmpty() ? dev->marketName() : dev->model();
        profiles->noteSeen(deviceId, hint, transportOfDevice(dev));
        refreshDeviceNames();
        refreshCenterDevice(deviceId);
        refreshLaunchpadIdentity(deviceId);
        refreshDeviceView();
    }, Qt::UniqueConnection);
    requestBrand(deviceId);
    prepareNativeNames(deviceId);
    updateNotifStatus();
    hookDevice(dev);
    QIcon icon(":/imgs/status/"+(dev->online() ? dev->status() : QStringLiteral("offline")));
    for (int i = 0; i < ui->devices->count(); i++) {
        if(ui->devices->itemData(i).toString() == dev->id()){
            ui->devices->setItemText(i, deviceDisplayName(deviceId));
            ui->devices->setItemIcon(i, icon);
            refreshStatusStrip();
            refreshCallPopupNames();
            return;
        }
    }

    ui->devices->addItem(icon, deviceDisplayName(deviceId), dev->id());
    refreshStatusStrip();
    refreshCallPopupNames();
    // A new phone is set up at once (install, permissions, pairing), not only when selected.
    QPointer<Device> guard(dev);
    QTimer::singleShot(0, this, [guard]() {
        if (!guard.isNull())
            guard->connectDevice();
    });
}

void MainWindow::removeDevice(QString id){
    const auto refresh = qScopeGuard([this, id] {
        scheduleStateRefresh();
        refreshCenterDevice(id);
        refreshLaunchpadIdentity(id);
    });
    unhookDevice(id);
    const bool wasCurrent = currentDeviceId == id;
    for (int i = 0; i < ui->devices->count(); ++i) {
        QString _id = ui->devices->itemData(i).toString();
        if(_id == id){
            const QSignalBlocker blocker(ui->devices);
            ui->devices->removeItem(i);
            devicesManager->deviceRemovedSlot(id);
            break;
        }
    }

    if(wasCurrent){
        ui->actionCast_main_screen->setChecked(false);
        ui->actionCast_virtual_desktop_size_screen->setChecked(false);
        ui->actionSound->setChecked(false);
        if (ui->devices->count() > 0){
            currentDeviceId = ui->devices->itemData(0).toString();
            ui->devices->setCurrentIndex(0);
        }else{
            currentDeviceId = "";
        }
    }
}

// void MainWindow::loadDeviceslist(QStringList lines){
//     // if (lastDevices == lines){
//     //     return;
//     // }
//     // lastDevices = lines;
//     // ui->devices->clear();
//     // devices.clear();

//     foreach (QString l, lines) {
//         if(l.contains("device ") || l.contains("offline ")){
//             Device* dev = new Device(l, &config, tray);
//             devices.insert(dev->id(), dev);
//             QString status = "";
//             if(l.contains("offline")){
//                 status = ":off";
//             }
//             ui->devices->addItem(dev->id()+status, dev->id());
//         }
//     }
//     if (currentDeviceId.isEmpty() && !devices.isEmpty() ){
//         currentDeviceId = devices.firstKey();
//         on_devices_currentIndexChanged(0);
//     }else{
//         loadLaunchers();
//     }
//     disconnect(deviceListLoader, SIGNAL(devices(QStringList)), this, SLOT(loadDeviceslist(QStringList)));
//     delete deviceListLoader;

//     // connectCurrentDevice();
// }

void MainWindow::connectCurrentDevice()
{
    Device *device = currentDevice();
    if (device == nullptr)
        return;
    device->connectDevice();
    // reloadLaunchers();
}


void MainWindow::requestAction(QString action, std::function<void(QProcess*)> onAdbFinished){
    Device *device = currentDevice();
    if (device == nullptr)
        return;
    return device->requestAction(action, onAdbFinished);
}

void MainWindow::requestAction(QString action, QMap<QString, QString> extras, std::function<void(QProcess*)> onAdbFinished) {
    Device *device = currentDevice();
    if (device == nullptr)
        return;
    return device->requestAction(action, extras, onAdbFinished);
}




//enable access notification
//9 and upper
// adb shell cmd notification allow_listener org.santech.notifyme/org.santech.notifyme.NotificationService
// adb shell cmd notification allow_listener/disallow_listener <package_name/notification_listener_class_name>
// adb shell settings put secure enabled_notification_listeners  <package_name/notification_listener_class_name>

//get current notifications from desktop app
// adb shell dumpsys notification --noredact | sed -n /extras/,/stats/p
// outpput cercano a un json
/** extras={
          android.title=String (Seguridad se está ejecutando)
          android.reduced.images=Boolean (true)
          android.text=String (Presiona para obtener más información o detener la app.)
          android.appInfo=ApplicationInfo (ApplicationInfo{72d36b8 com.miui.securitycenter})
      }
      stats=SingleNotificationStats{posttimeElapsedMs=68120, posttimeToFirstClickMs=-1, posttimeToDismissMs=-1, airtimeCount=0, airtimeMs=0, currentAirtimeStartElapsedMs=-1, airtimeExpandedMs=0, posttimeToFirstVisibleExpansionMs=-1, currentAirtimeExpandedStartElapsedMs=-1, requestedImportance=3, naturalImportance=5, isNoisy=true}
**/


//start broadcast
//adb shell 'am broadcast -a android.intent.action.VIEW -n org.santech.notifyme/org.santech.notifyme.BroadcastReceiver --es sms_body "test from adb"'


void MainWindow::launchersClearredSlot(QString id){
    if (loadedLaunchersDeviceId == id)
        loadedLaunchersDeviceId.clear();
    if (currentDeviceId == id)
        pendingLaunchersDeviceId = id;
    restartAppsWait();
    if (LaunchpadWindow *home = launchpads.value(id).data())
        home->setApps(QList<LaunchpadApp>());
    if (currentDeviceId != "" && currentDevice() != nullptr && currentDevice()->id() != id){
        return;
    }
    // launchers.clear();
    while (QLayoutItem *item = appsLayout->takeAt(0)) {
        if (QWidget *widget = item->widget()) {
            widget->hide();
            // widget->deleteLater();
            delete widget;
        }
        delete item;
    }
    currentApp = nullptr;
    scheduleStateRefresh();
    // ui->appListLayout->layout()->removeItem(appsLayout);
    // delete appsLayout;
}

void MainWindow::on_devices_currentIndexChanged(int index)
{
    // if (!currentDeviceId.isEmpty()){
    //     Device* dev = currentDevice();
    //     if(dev != nullptr){
    //         disconnect(dev, SIGNAL(addLauncher(LauncherInfo*,QString)));
    //         disconnect(dev, SIGNAL(launchersClearred(QString)));
    //     }
    // }
    QString id = ui->devices->itemData(index).toString();
    if (currentDeviceId != id)
        verifiedDeviceId.clear();   // device actions wait for the check of the newly selected phone
    currentDeviceId = id;
    restartAppsWait();
    scheduleStateRefresh();
    connectCurrentDevice();
    reloadLaunchers();
    refreshStatusStrip();

}


void MainWindow::reloadLaunchers(){
    launchersClearredSlot(currentDeviceId);
    loadedLaunchersDeviceId.clear();
    pendingLaunchersDeviceId = currentDeviceId;
    restartAppsWait();
    requestAction(Defs::KEY_GET_LAUNCHERS);
    scheduleStateRefresh();
}

void MainWindow::loadLaunchers(){
    Device *device = currentDevice();
    if (device == nullptr)
        return;
    // appsLayout = new WrapLayout(0);
    // ui->appListLayout->insertLayout(0, appsLayout);
    launchersSetSlot(device->launchers(), currentDeviceId);
}

void MainWindow::appClosedSlot(Device *device, QString pkgid){
    if (pkgid == Defs::ActionCallAudio)
        return; // call "Listen" audio: handled by the call panel
    if (device == nullptr || device != currentDevice())
        return;
    if(pkgid == Defs::ActionMainScreen){
        ui->actionCast_main_screen->setChecked(false);
    }else if(pkgid == Defs::ActionVirtualDesktop){
        ui->actionCast_virtual_desktop_size_screen->setChecked(false);
    }else{
        device->stopScrcpy(pkgid);
    }
    if(config.coherenceEnabled(device->id()) && device->scrcpyCount() <= 1){
        device->castAudioStop();
        ui->actionSound->setChecked(false);
    }
}

void MainWindow::launchersSetSlot(QSet<LauncherInfo*> launchers, QString deviceId){
    // Only a payload for the currently selected serial can complete the loading state.
    Device *device = currentDevice();
    if (device == nullptr || deviceId != device->id())
        return;

    loadedLaunchersDeviceId = deviceId;
    if (pendingLaunchersDeviceId == deviceId)
        pendingLaunchersDeviceId.clear();
    // A pending fup:// request may be waiting for exactly this launcher list.
    const auto retry = qScopeGuard([this] { retryPendingLaunch(); });
    if (launchpads.contains(deviceId))
        fillLaunchpad(deviceId);
    foreach (LauncherInfo *info, launchers) {
        addLauncherSlot(info, deviceId);
    }
    if (appListRefreshPending) {
        appListRefreshPending = false;
        showTrayInfo(tr("List refreshed: %n app(s)", "msg.apps.refreshed", appsLayout->count()));
    }
}

void MainWindow::addLauncherSlot(LauncherInfo* info, QString id){
    if (LaunchpadWindow *home = launchpads.value(id).data()) {
        LaunchpadApp app;
        app.pkgId = info->pkgId;
        app.activity = info->activityId;
        app.label = info->label;
        home->addApp(app);
        home->reloadIcons(info->pkgId);
    }
    Device *device = currentDevice();
    if (device == nullptr || id != device->id())
        return;
    QString iconPath = Defs::localIconsPath(id)+info->pkgId;
    for (int i = 0; i < appsLayout->count(); i++) {
        AppButton *existing = appAt(appsLayout, i);
        if (existing == nullptr)
            continue;
        if (existing->property(Defs::KEY_GET_PACKAGES.toUtf8()) == info->pkgId &&
            existing->property(Defs::KEY_GET_LAUNCHERS.toUtf8()) == info->activityId &&
            existing->property(Defs::KEY_GET_LABEL.toUtf8()) == info->label) {
            existing->setIconFile(iconPath);
            return;
        }
    }
    AppButton *btn = new AppButton(nullptr);
    btn->setIconFile(iconPath);
    // The label comes from the phone: painted as plain text, never as a mnemonic.
    btn->setLabel(info->label);
    btn->setProperty(Defs::KEY_GET_PACKAGES.toUtf8(), info->pkgId);
    btn->setProperty(Defs::KEY_GET_LAUNCHERS.toUtf8(), info->activityId);
    btn->setProperty(Defs::KEY_GET_LABEL.toUtf8(), info->label);
    btn->setProperty("deviceId", id);
    btn->setProperty("fupBaseIconPath", iconPath);
    const QString query = searchEdit->text().trimmed();
    btn->filterMatch = query.isEmpty() || info->label.contains(query, Qt::CaseInsensitive);
    if (!btn->filterMatch)
        btn->setVisible(false);
    connect(btn, &QToolButton::clicked, this, [this, btn]() {
        setCurrentAppButton(static_cast<AppButton *>(btn), false);
        onAppClick(btn);
    });
    btn->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(btn, &QWidget::customContextMenuRequested, this, [this, btn](const QPoint &p) {
        showAppContextMenu(btn, btn->mapToGlobal(p));
    });
    btn->installEventFilter(this);
    updateLauncherMark(btn);  // also sets the tooltip and the accessible texts
    appsLayout->addWidget(btn);
    scheduleStateRefresh();
}

// Sets the tooltip, the accessible texts and the badge of an app that already has a native launcher.
void MainWindow::updateLauncherMark(QToolButton *btn){
    AppButton *app = dynamic_cast<AppButton *>(btn);
    if (app == nullptr)
        return;
    const QString pkgId = app->property(Defs::KEY_GET_PACKAGES.toUtf8()).toString();
    const QString deviceId = app->property("deviceId").toString();
    const QString label = app->property(Defs::KEY_GET_LABEL.toUtf8()).toString();
    const bool marked = nativeLaunchers && nativeLaunchers->isSupported()
                        && Device::isValidPackageId(pkgId) && nativeLaunchers->hasLauncher(deviceId, pkgId);
    // Tooltips auto-detect rich text: the phone text is escaped and wrapped so it stays plain.
    QString tip = "<span>" + label.toHtmlEscaped() + "</span>";
    if (marked)
        tip += "<br><span>" + tr("Has a launcher on this computer", "launcher.tooltip.has").toHtmlEscaped()
               + "</span>";
    app->setToolTip(tip);
    app->setAccessibleName(marked ? tr("%1, with launcher", "ui.app.with_launcher").arg(label) : label);
    app->setAccessibleDescription(tr("Click to open. The context menu has more options.", "ui.app.hint"));
    app->setMarked(marked);
}

void MainWindow::refreshLauncherMarks(){
    for (int i = 0; i < appsLayout->count(); i++)
        updateLauncherMark(appAt(appsLayout, i));
}

// Builds the writer spec for an app of the device's launcher list (package id validated).
bool MainWindow::launcherSpecFor(Device *device, const QString &pkgId, NativeLauncherSpec *spec) const{
    if (device == nullptr || !Device::isValidPackageId(pkgId))
        return false;
    foreach (LauncherInfo *info, device->launchers()) {
        if (info->pkgId != pkgId)
            continue;
        spec->pkgId = info->pkgId;
        spec->label = info->label;
        spec->iconPath = Defs::localIconsPath(device->id()) + info->pkgId;
        spec->deviceName = deviceDisplayName(device->id());
        return true;
    }
    return false;
}

void MainWindow::addAppLauncher(const QString &deviceId, const QString &pkgId){
    Device *device = devicesManager->get(deviceId);
    if (device == nullptr || !nativeLaunchers)
        return;
    prepareNativeNames(deviceId);
    NativeLauncherSpec spec;
    if (!launcherSpecFor(device, pkgId, &spec)) {
        showTrayInfo(tr("This app is not in the phone list.", "launcher.msg.unknown"));
        return;
    }
    const NativeLauncherResult r = nativeLaunchers->createLauncher(deviceId, spec);
    if (r.succeeded > 0)
        applyFolderIcons(deviceId);
    if (r.succeeded > 0)
        showTrayInfo(tr("Launcher created for %1.", "launcher.msg.created").arg(spec.label));
    else
        showTrayInfo(tr("Could not create the launcher for %1.", "launcher.msg.create_failed").arg(spec.label)
                     + (r.errorText.isEmpty() ? QString() : " " + r.errorText), true);
    refreshLauncherMarks();
}

void MainWindow::removeAppLauncher(const QString &deviceId, const QString &pkgId){
    Device *device = devicesManager->get(deviceId);
    if (device == nullptr || !nativeLaunchers || !Device::isValidPackageId(pkgId))
        return;
    NativeLauncherSpec spec;
    const QString name = launcherSpecFor(device, pkgId, &spec) ? spec.label : pkgId;
    const NativeLauncherResult r = nativeLaunchers->removeLauncher(deviceId, pkgId);
    if (r.failed > 0)
        showTrayInfo(tr("Could not remove the launcher for %1.", "launcher.msg.remove_failed").arg(name), true);
    else if (r.succeeded > 0)
        showTrayInfo(tr("Launcher removed for %1.", "launcher.msg.removed").arg(name));
    else
        showTrayInfo(tr("%1 had no launcher.", "launcher.msg.none").arg(name));
    refreshLauncherMarks();
}

void MainWindow::copyAppLink(const QString &deviceId, const QString &pkgId){
    if (!Device::isValidPackageId(pkgId))
        return;
    QApplication::clipboard()->setText(NativeLauncherWriter::launchUrl(deviceId, pkgId));
    showTrayInfo(tr("Link copied.", "launcher.msg.link_copied"));
}

bool MainWindow::isPinnedToHome(const QString &deviceId, const QString &pkgId) const{
    if (deviceId.isEmpty() || !Device::isValidPackageId(pkgId))
        return false;
    LaunchpadSettings settings(deviceId);
    settings.load();
    return settings.isPinned(pkgId);
}

void MainWindow::applyHomePin(const QString &deviceId, const QString &pkgId, bool pin){
    if (deviceId.isEmpty() || !Device::isValidPackageId(pkgId))
        return;
    LaunchpadSettings settings(deviceId);
    settings.load();
    if (settings.setPinnedFlag(pkgId, pin))
        settings.save();
    // An open Home keeps its own copy of the settings: make it read them again.
    if (LaunchpadWindow *home = launchpads.value(deviceId).data())
        home->reloadSettings();
}

void MainWindow::showAppContextMenu(QToolButton *btn, const QPoint &globalPos){
    if (btn == nullptr || appMenuOpen)
        return;
    const QString pkgId = btn->property(Defs::KEY_GET_PACKAGES.toUtf8()).toString();
    const QString label = btn->property(Defs::KEY_GET_LABEL.toUtf8()).toString();
    const QString deviceId = btn->property("deviceId").toString();
    if (!Device::isValidPackageId(pkgId))
        return;
    // The keyboard and the pointer can both ask for the menu: only one at a time.
    appMenuOpen = true;
    const auto reset = qScopeGuard([this] { appMenuOpen = false; });
    QMenu menu(this);
    QAction *open = menu.addAction(tr("Open", "launcher.menu.open"), this,
                                   [this, deviceId, pkgId, label]() { launchApp(deviceId, pkgId, label); });
    QFont bold = open->font();
    bold.setBold(true);
    open->setFont(bold);
    menu.addAction(tr("Open as phone screen", "launcher.menu.open_phone"), this,
                   [this, deviceId, pkgId, label]() {
                       showTrayInfo(tr("Opening %1 on the phone screen...", "msg.opening_phone").arg(label));
                       launchApp(deviceId, pkgId, label, true);
                   });
    menu.addAction(tr("Settings...", "launcher.menu.settings"), this, [this, deviceId, pkgId, label]() {
        AppSettingsDialog dialog(&config, deviceId, pkgId, label, this);
        dialog.exec();
    });
    menu.addSeparator();
    const bool pinned = isPinnedToHome(deviceId, pkgId);
    menu.addAction(pinned ? tr("Remove from Home", "home.unpin") : tr("Pin to Home", "home.pin"), this,
                   [this, deviceId, pkgId, pinned]() { emit homePinRequested(deviceId, pkgId, !pinned); });
    if (nativeLaunchers && nativeLaunchers->isSupported()) {
        if (nativeLaunchers->hasLauncher(deviceId, pkgId))
            menu.addAction(tr("Remove launcher", "launcher.menu.remove"), this,
                           [this, deviceId, pkgId]() { removeAppLauncher(deviceId, pkgId); });
        else
            menu.addAction(tr("Add launcher", "launcher.menu.add"), this,
                           [this, deviceId, pkgId]() { addAppLauncher(deviceId, pkgId); });
    }
    menu.addSeparator();
    menu.addAction(tr("Copy fup:// link", "launcher.menu.copy_link"), this,
                   [this, deviceId, pkgId]() { copyAppLink(deviceId, pkgId); });
    // The app on the phone itself: needs adb, so it is off for a phone reached only over Wi-Fi.
    menu.addSeparator();
    Device *managed = devicesManager != nullptr ? devicesManager->get(deviceId) : nullptr;
    const bool canManage = managed != nullptr && managed->online() && managed->adbPresent() && !managed->isRemote();
    menu.setToolTipsVisible(true);
    const struct { QString text; const char *action; } phoneActions[] = {
        {tr("Force stop", "launcher.menu.force_stop"), "force_stop"},
        {tr("Clear cache", "launcher.menu.clear_cache"), "clear_cache"},
        {tr("Clear data...", "launcher.menu.clear_data"), "clear_data"},
        {tr("Uninstall...", "launcher.menu.uninstall"), "uninstall"}};
    for (const auto &entry : phoneActions) {
        const QString action = QLatin1String(entry.action);
        QAction *a = menu.addAction(entry.text, this, [this, deviceId, pkgId, action]() {
            phoneAppAction(deviceId, pkgId, action);
        });
        a->setEnabled(canManage);
        if (!canManage)
            a->setToolTip(tr("Needs a phone connected with adb.", "launcher.menu.needs_adb"));
    }
    menu.exec(globalPos);
}

void MainWindow::phoneAppAction(const QString &deviceId, const QString &pkgId, const QString &actionName)
{
    PhoneAppActions::Action action;
    Device *device = devicesManager != nullptr ? devicesManager->get(deviceId) : nullptr;
    if (!PhoneAppActions::parseAction(actionName, &action) || !PhoneAppActions::isValidPackage(pkgId))
        return;
    if (device == nullptr || !device->online() || !device->adbPresent() || device->isRemote()) {
        showTrayInfo(tr("Needs a phone connected with adb.", "launcher.menu.needs_adb"), true);
        return;
    }
    QString label = pkgId;
    foreach (LauncherInfo *info, device->launchers()) {
        if (info->pkgId == pkgId) {
            label = info->label;
            break;
        }
    }
    const QString deviceName = deviceDisplayName(deviceId);
    const bool destructive = action == PhoneAppActions::Action::ClearData || action == PhoneAppActions::Action::Uninstall;
    if (!destructive) {
        runPhoneAppAction(device, pkgId, label, action);
        return;
    }
    const bool uninstall = action == PhoneAppActions::Action::Uninstall;
    auto *box = new QMessageBox(QMessageBox::Warning,
                                uninstall ? tr("Uninstall", "app.uninstall.title") : tr("Clear data", "app.clear_data.title"),
                                uninstall ? tr("Uninstall %1 from %2?", "app.uninstall.text").arg(label, deviceName)
                                          : tr("Clear all the data of %1 on %2?", "app.clear_data.text").arg(label, deviceName),
                                QMessageBox::Yes | QMessageBox::Cancel, this);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setTextFormat(Qt::PlainText);
    box->setInformativeText(uninstall ? tr("The app and its data are removed from the phone.", "app.uninstall.info")
                                      : tr("Accounts, settings and files of the app are deleted. This cannot be undone.", "app.clear_data.info"));
    box->setDefaultButton(QMessageBox::Cancel);
    box->button(QMessageBox::Yes)->setText(uninstall ? tr("Uninstall", "app.uninstall.title") : tr("Clear data", "app.clear_data.title"));
    QPointer<Device> guard(device);
    connect(box, &QDialog::finished, this, [this, guard, pkgId, label, action](int result) {
        if (result == QMessageBox::Yes && !guard.isNull())
            runPhoneAppAction(guard.data(), pkgId, label, action);
    });
    native_dialogs::open(box);
}

// The buttons work on the phone the control center shows, and only when adb can reach it.
bool MainWindow::deviceVerified(Device *dev)
{
    if (dev == nullptr || !dev->online()) {
        if (dev == nullptr || verifiedDeviceId == dev->id())
            verifiedDeviceId.clear();   // it has to be checked again when it comes back
        return false;
    }
    if (verifiedDeviceId == dev->id())
        return true;
    if (verifyingDeviceId == dev->id())
        return false;
    verifyingDeviceId = dev->id();
    const QString id = dev->id();
    QPointer<MainWindow> self(this);
    auto finish = [self, id](bool ok) {
        if (self.isNull())
            return;
        if (self->verifyingDeviceId == id)
            self->verifyingDeviceId.clear();
        if (ok)
            self->verifiedDeviceId = id;
        self->scheduleStateRefresh();
        self->refreshMaintenanceActions();
    };
    if (!dev->adbPresent() || dev->isRemote()) {
        // No adb to ask: the phone reaching the desktop is the check; give the link a moment.
        QTimer::singleShot(800, this, [finish]() { finish(true); });
        return false;
    }
    auto *p = new QProcess(this);
    connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [p, finish](int code, QProcess::ExitStatus) {
        finish(code == 0 && QString::fromUtf8(p->readAllStandardOutput()).trimmed() == QLatin1String("device"));
        p->deleteLater();
    });
    connect(p, &QProcess::errorOccurred, this, [p, finish](QProcess::ProcessError) { finish(false); p->deleteLater(); });
    QTimer::singleShot(8000, p, [p]() { if (p->state() != QProcess::NotRunning) p->kill(); });
    p->start(config.adbPath(), {QStringLiteral("-s"), dev->adbSerial(), QStringLiteral("get-state")});
    return false;
}

void MainWindow::refreshMaintenanceActions()
{
    if (actionClearCache == nullptr)
        return;
    Device *dev = devicesManager != nullptr ? devicesManager->get(boundDeviceId.isEmpty() ? currentDeviceId : boundDeviceId) : nullptr;
    const bool usable = deviceVerified(dev) && dev->adbPresent() && !dev->isRemote();
    actionClearCache->setEnabled(usable);
    actionClearTmp->setEnabled(usable);
    actionReboot->setEnabled(usable);
    const bool emulator = usable && DeviceMaintenance::isEmulatorSerial(dev->adbSerial());
    actionWipe->setEnabled(emulator);
    actionWipe->setToolTip(emulator ? tr("Erase all the data of this emulator (emulators only)", "maint.wipe.tip")
                                    : tr("Only available for an emulator connected with adb", "maint.wipe.unavailable"));
}

DeviceMaintenance *MainWindow::maintenanceService()
{
    if (maintenance == nullptr) {
        maintenance = new DeviceMaintenance(this);
        connect(maintenance, &DeviceMaintenance::finished, this, [this](const DeviceMaintenance::Result &result) {
            showTrayInfo(result.message, !result.ok);
            if (!result.ok && !result.detail.isEmpty()) {
                QMessageBox box(QMessageBox::Warning, tr("Device maintenance", "maint.title"), result.message, QMessageBox::Ok, this);
                box.setTextFormat(Qt::PlainText);
                box.setDetailedText(result.detail);
                native_dialogs::exec(&box);
            }
            emulatorToggleBusy = false;
            refreshMaintenanceActions();
            scheduleStateRefresh();
        });
    }
    return maintenance;
}

// Emulators only: one button that starts the virtual device when it is off and stops it when it is on.
void MainWindow::emulatorPower(bool alternate)
{
    const bool headless = alternate;
    const QString id = boundDeviceId;
    if (id.isEmpty() || !DeviceMaintenance::isEmulatorSerial(id) || emulatorToggleBusy)
        return;
    Device *device = devicesManager != nullptr ? devicesManager->get(id) : nullptr;
    if (device != nullptr && device->online()) {
        runMaintenance(alternate ? DeviceMaintenance::Action::KillEmulator : DeviceMaintenance::Action::StopEmulator);
        return;
    }
    QString avd = profiles != nullptr ? profiles->avdName(id) : QString();
    if (!DeviceMaintenance::validAvdName(avd)) {
        // Never seen running: ask the SDK which virtual devices exist.
        const QStringList avds = DeviceMaintenance::listAvds();
        if (avds.isEmpty()) {
            showTrayInfo(tr("No virtual device found. Create one in Android Studio or set ANDROID_SDK_ROOT.", "maint.start.no_avd"), true);
            return;
        }
        bool ok = true;
        avd = avds.size() == 1 ? avds.first()
                               : QInputDialog::getItem(this, tr("Start emulator", "maint.start.title"),
                                                       tr("Virtual device to start:", "maint.start.pick"), avds, 0, false, &ok);
        if (!ok || avd.isEmpty())
            return;
        if (profiles != nullptr)
            profiles->setAvdName(id, avd);
    }
    emulatorToggleBusy = true;
    showTrayInfo(tr("Starting %1...", "maint.start.running").arg(avd));
    maintenanceService()->startEmulator(avd, headless);
}

// Reads the AVD name of a connected emulator once, so it can be started again after it is stopped.
void MainWindow::rememberAvdName(const QString &id)
{
    if (profiles == nullptr || !DeviceMaintenance::isEmulatorSerial(id) || !profiles->avdName(id).isEmpty()
        || avdQueryId == id)
        return;
    Device *dev = devicesManager != nullptr ? devicesManager->get(id) : nullptr;
    if (dev == nullptr || !dev->online() || !dev->adbPresent() || dev->isRemote())
        return;
    avdQueryId = id;
    auto *p = new QProcess(this);
    QPointer<MainWindow> self(this);
    connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [p, self, id](int code, QProcess::ExitStatus) {
        if (!self.isNull()) {
            const QString avd = QString::fromUtf8(p->readAllStandardOutput()).remove(QLatin1Char('\r'))
                                    .split(QLatin1Char('\n'), Qt::SkipEmptyParts).value(0).trimmed();
            if (code == 0 && DeviceMaintenance::validAvdName(avd) && self->profiles != nullptr) {
                self->profiles->setAvdName(id, avd);
                self->scheduleStateRefresh();
            }
            self->avdQueryId.clear();
        }
        p->deleteLater();
    });
    connect(p, &QProcess::errorOccurred, this, [p, self](QProcess::ProcessError) {
        if (!self.isNull())
            self->avdQueryId.clear();
        p->deleteLater();
    });
    QTimer::singleShot(8000, p, [p]() { if (p->state() != QProcess::NotRunning) p->kill(); });
    p->start(config.adbPath(), {QStringLiteral("-s"), dev->adbSerial(), QStringLiteral("emu"), QStringLiteral("avd"), QStringLiteral("name")});
}

void MainWindow::runMaintenance(DeviceMaintenance::Action action)
{
    Device *device = devicesManager != nullptr ? devicesManager->get(boundDeviceId.isEmpty() ? currentDeviceId : boundDeviceId) : nullptr;
    if (device == nullptr || !device->online() || !device->adbPresent() || device->isRemote()) {
        showTrayInfo(tr("Needs a phone connected with adb.", "launcher.menu.needs_adb"), true);
        return;
    }
    const QString name = deviceDisplayName(device->id());
    QPointer<Device> guard(device);
    auto start = [this, guard, action, name]() {
        if (guard.isNull())
            return;
        maintenanceService();
        showTrayInfo(action == DeviceMaintenance::Action::ClearCache ? tr("Clearing caches on %1...", "maint.cache.running").arg(name)
                     : action == DeviceMaintenance::Action::ClearTmp ? tr("Emptying the temporary folder on %1...", "maint.tmp.running").arg(name)
                     : action == DeviceMaintenance::Action::Reboot ? tr("Restarting %1...", "maint.reboot.running").arg(name)
                     : action == DeviceMaintenance::Action::StopEmulator ? tr("Stopping %1...", "maint.stop.running").arg(name)
                     : action == DeviceMaintenance::Action::KillEmulator ? tr("Killing %1...", "maint.kill.running").arg(name)
                                                                      : tr("Wiping %1...", "maint.wipe.running").arg(name));
        maintenance->run(config.adbPath(), guard->adbSerial(), action);
    };
    if (action == DeviceMaintenance::Action::ClearCache) {
        start();   // harmless: Android rebuilds caches as needed
        return;
    }
    const bool wipe = action == DeviceMaintenance::Action::WipeEmulator;
    const bool restart = action == DeviceMaintenance::Action::Reboot;
    const bool stop = action == DeviceMaintenance::Action::StopEmulator;
    const bool kill = action == DeviceMaintenance::Action::KillEmulator;
    QMessageBox box(QMessageBox::Warning,
                    wipe ? tr("Wipe emulator", "maint.wipe.title")
                         : restart ? tr("Restart device", "maint.reboot")
                         : stop ? tr("Stop emulator", "maint.stop.title")
                         : kill ? tr("Kill emulator", "maint.kill.title") : tr("Clear temporary folder", "maint.tmp"),
                    wipe ? tr("Wipe %1?", "maint.wipe.text").arg(name)
                         : restart ? tr("Restart %1?", "maint.reboot.text").arg(name)
                         : stop ? tr("Stop %1?", "maint.stop.text").arg(name)
                         : kill ? tr("Kill %1?", "maint.kill.text").arg(name)
                                : tr("Empty the temporary folder of %1?", "maint.tmp.text").arg(name),
                    QMessageBox::NoButton, this);
    box.setTextFormat(Qt::PlainText);
    box.setInformativeText(wipe ? tr("The emulator is closed and started again with all its apps, accounts and files erased. This cannot be undone.", "maint.wipe.info")
                           : restart ? tr("The device restarts now. Open apps are closed and FUP windows of this device stop until it is back.", "maint.reboot.info")
                           : stop ? tr("The emulator is asked to shut down (SIGTERM). Open apps are closed and FUP windows of this device stop.", "maint.stop.info")
                           : kill ? tr("The emulator process is killed at once (SIGKILL). Unsaved state is lost and it may need a full boot next time.", "maint.kill.info")
                                  : tr("Files that adb and FUP left in /data/local/tmp are removed. Open FUP windows of this device may need to be opened again.", "maint.tmp.info"));
    QPushButton *go = box.addButton(wipe ? tr("Wipe", "maint.wipe.button")
                                         : restart ? tr("Restart", "maint.reboot.button")
                                         : stop ? tr("Stop", "cc.act.emu_stop")
                                         : kill ? tr("Kill", "maint.kill.button") : tr("Empty", "maint.tmp.button"),
                                    (wipe || kill) ? QMessageBox::DestructiveRole : QMessageBox::AcceptRole);
    QPushButton *cancel = box.addButton(tr("Cancel", "quit.cancel"), QMessageBox::RejectRole);
    box.setDefaultButton(cancel);
    box.setEscapeButton(cancel);
    native_dialogs::exec(&box);
    if (box.clickedButton() == go)
        start();
}

void MainWindow::runPhoneAppAction(Device *device, const QString &pkgId, const QString &label,
                                   PhoneAppActions::Action action)
{
    if (phoneActions == nullptr) {
        phoneActions = new PhoneAppActions(this);
        connect(phoneActions, &PhoneAppActions::finished, this, [this](const PhoneAppActions::Result &result) {
            // The label is looked up again: it is only used in the messages.
            const QString name = result.package;
            qInfo() << "phone app action finished" << int(result.action) << name << result.ok << result.errorCode;
            QString shown = name;
            for (Device *dev : devicesManager->allDevices()) {
                foreach (LauncherInfo *info, dev->launchers()) {
                    if (info->pkgId == name)
                        shown = info->label;
                }
            }
            QString done;
            QString failed;
            switch (result.action) {
            case PhoneAppActions::Action::ForceStop:
                done = tr("%1 was stopped.", "app.msg.stopped"); failed = tr("Could not stop %1.", "app.msg.stop_failed"); break;
            case PhoneAppActions::Action::ClearCache:
                done = tr("Cache of %1 cleared.", "app.msg.cache_cleared"); failed = tr("Could not clear the cache of %1.", "app.msg.cache_failed"); break;
            case PhoneAppActions::Action::ClearData:
                done = tr("Data of %1 cleared.", "app.msg.data_cleared"); failed = tr("Could not clear the data of %1.", "app.msg.data_failed"); break;
            case PhoneAppActions::Action::Uninstall:
                done = tr("%1 uninstalled.", "app.msg.uninstalled"); failed = tr("Could not uninstall %1.", "app.msg.uninstall_failed"); break;
            }
            if (result.ok) {
                showTrayInfo(done.arg(shown));
                if (result.action == PhoneAppActions::Action::Uninstall)
                    refreshAppList();
            } else {
                showTrayInfo(failed.arg(shown) + QLatin1Char(' ') + result.error, true);
            }
        });
    }
    Q_UNUSED(label)
    // The window of the app (if open) goes away with it.
    if (action != PhoneAppActions::Action::ClearCache && device->scrcpyStatus(pkgId) == QProcess::Running)
        device->stopScrcpy(pkgId);
    phoneActions->run(config.adbPath(), device->adbSerial(), action, pkgId);
}

void MainWindow::showGridContextMenu(const QPoint &pos){
    showGridMenuAt(ui->scrollAreaWidgetContents->mapToGlobal(pos));
}

void MainWindow::showGridMenuAt(const QPoint &globalPos){
    Device *device = currentDevice();
    QMenu menu(this);
    if (nativeLaunchers && nativeLaunchers->isSupported()) {
        QAction *addAll = menu.addAction(tr("Add all launchers", "launcher.menu.add_all"), this,
                                         &MainWindow::createNativeLaunchers);
        QAction *removeAll = menu.addAction(tr("Remove all launchers", "launcher.menu.remove_all"), this,
                                            &MainWindow::removeNativeLaunchers);
        addAll->setEnabled(device != nullptr);
        removeAll->setEnabled(device != nullptr);
        menu.addSeparator();
    }
    QAction *refresh = menu.addAction(tr("Refresh app list", "launcher.menu.refresh"), this,
                                      &MainWindow::refreshAppList);
    refresh->setEnabled(device != nullptr);
    menu.exec(globalPos);
}


void MainWindow::onAppClick(QWidget *w){
    if (w == nullptr)
        return;

    const QString pkgId = w->property(Defs::KEY_GET_PACKAGES.toUtf8()).toString();
    const QString actyLabel = w->property(Defs::KEY_GET_LABEL.toUtf8()).toString();
    const QString deviceId = w->property("deviceId").toString();
    launchApp(deviceId, pkgId, actyLabel);
}

void MainWindow::launchApp(const QString &deviceId, const QString &pkgId, const QString &actyLabel,
                           bool onPhoneScreen){
    QPointer<Device> device = currentDevice();
    if (device.isNull())
        return;

    if (deviceId != currentDeviceId)
        return;

    // The package id arrives from the phone: only a valid package name goes any further.
    if (!Device::isValidPackageId(pkgId)) {
        qWarning() << "ignoring launcher with invalid package id" << pkgId;
        return;
    }

    // Only linked over FUP Wi-Fi: windows and app launching need adb, so offer ways to get it.
    if (device->isRemote()) {
        openAdbWifiLinker(deviceId);
        return;
    }

    // Coherence mode: one scrcpy window and virtual display per app.
    // Otherwise the app opens on the mirrored main screen.
    // onPhoneScreen forces the second behaviour for this launch.
    // An app can be set to always open on the phone screen (its settings, in the context menu).
    onPhoneScreen = onPhoneScreen || config.deviceSetting(deviceId, AppSettingsDialog::phoneScreenKey(pkgId)).toBool();
    const bool virtualDisplay = config.coherenceEnabled(deviceId) && !onPhoneScreen;
    const QString id = virtualDisplay ? pkgId : Defs::ActionMainScreen;
    const QString label = virtualDisplay ? actyLabel : deviceDisplayName(deviceId);
    if (!virtualDisplay)
        ui->actionSound->setChecked(true);

    if (device->scrcpyStatus(id) == QProcess::Running) {
        device->raiseWindow(id, label);
        if (!virtualDisplay)
            device->launchApp(pkgId);
        return;
    }

    device->stopScrcpy(id);
    if (virtualDisplay) {
        device->castAudioStart();
        ui->actionSound->setChecked(true);
        // runScrcpy asks scrcpy for a new display and starts the app on it.
        device->runScrcpy(id, label);
        warnIfLocked(device, actyLabel);
    } else {
        device->runScrcpy(id, label, QStringList() << "--start-app=" + pkgId);
    }
}

// Asks the phone over adb whether its lock screen is up; `done(locked)` runs later (false when unknown).
void MainWindow::withLockState(Device *device, std::function<void(bool)> done)
{
    if (device == nullptr || device->isRemote() || !device->adbPresent()) {
        done(false);
        return;
    }
    auto *p = new QProcess(this);
    connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [p, done](int code, QProcess::ExitStatus) {
        done(code == 0 && QString::fromUtf8(p->readAllStandardOutput()).trimmed().toInt() > 0);
        p->deleteLater();
    });
    connect(p, &QProcess::errorOccurred, this, [p, done](QProcess::ProcessError) { done(false); p->deleteLater(); });
    QTimer::singleShot(8000, p, [p]() { if (p->state() != QProcess::NotRunning) p->kill(); });
    // Keyguard showing, or the lock screen over a dream / always-on display.
    p->start(config.adbPath(), {QStringLiteral("-s"), device->adbSerial(), QStringLiteral("shell"),
                                QStringLiteral("dumpsys window | grep -c -E 'isKeyguardShowing=true|mDreamingLockscreen=true'")});
}

// A locked phone does not start the app on its virtual display until it is unlocked: say so.
void MainWindow::warnIfLocked(Device *device, const QString &appLabel)
{
    if (device == nullptr)
        return;
    const QString name = deviceDisplayName(device->id());
    QPointer<MainWindow> self(this);
    withLockState(device, [self, name, appLabel](bool locked) {
        if (locked && !self.isNull())
            self->showTrayInfo(tr("%1 is locked. %2 will open when you unlock it.", "launch.locked").arg(name, appLabel), true);
    });
}

// Returns true when the request was handled (started or definitively rejected).
bool MainWindow::tryLaunch(const QString &deviceId, const QString &pkgId){
    if (!Device::isValidPackageId(pkgId))
        return true;

    int index = -1;
    for (int i = 0; i < ui->devices->count(); ++i) {
        if (ui->devices->itemData(i).toString() == deviceId) {
            index = i;
            break;
        }
    }
    if (index < 0)
        return false;

    if (deviceId != currentDeviceId)
        ui->devices->setCurrentIndex(index);
    Device *device = currentDevice();
    if (device == nullptr || device->id() != deviceId)
        return false;

    QString label;
    bool found = false;
    foreach (LauncherInfo *info, device->launchers()) {
        if (info->pkgId == pkgId) {
            label = info->label;
            found = true;
            break;
        }
    }
    if (!found)
        return false;

    // Opened without asking: the link is the user's own launcher. Package ids are validated and
    // requests are rate limited before this point.
    launchApp(deviceId, pkgId, label);
    return true;
}

void MainWindow::confirmUrlLaunch(const QString &deviceId, const QString &pkgId, const QString &label){
    if (confirmingLaunch) {
        qWarning() << "fup:// launch ignored: another confirmation is open";
        return;
    }
    Device *device = currentDevice();
    const QString deviceName = device != nullptr ? deviceDisplayName(deviceId) : deviceId;

    confirmingLaunch = true;
    QMessageBox *box = new QMessageBox(QMessageBox::Question, "FUP",
                                       QString(), QMessageBox::Yes | QMessageBox::No, this);
    box->setAttribute(Qt::WA_DeleteOnClose);
    // Labels and names come from the phone: never interpreted as rich text.
    box->setTextFormat(Qt::PlainText);
    box->setText(tr("A link wants to open \"%1\" (%2) on %3. Open it?", "link.confirm.text")
                     .arg(label, pkgId, deviceName));
    box->setDefaultButton(QMessageBox::No);
    QCheckBox *remember = new QCheckBox(tr("Do not ask again for this app", "link.confirm.remember"), box);
    box->setCheckBox(remember);
    QPointer<MainWindow> self(this);
    connect(box, &QDialog::finished, this, [self, box, remember, deviceId, pkgId, label](int result) {
        if (self.isNull())
            return;
        self->confirmingLaunch = false;
        if (result != QMessageBox::Yes)
            return;
        if (remember->isChecked())
            self->config.setUrlLaunchApproved(deviceId, pkgId);
        // The device may have changed while the dialog was open: launchApp checks it again.
        self->launchApp(deviceId, pkgId, label);
        Q_UNUSED(box)
    });
    native_dialogs::open(box);
}

bool MainWindow::confirmQuit(){
    int running = 0;
    const QList<Device*> devs = devicesManager->allDevices();
    for (Device *dev : devs)
        running += dev->runningScrcpyCount();
    if (running == 0) {
        quitting = true;
        return true;
    }

    QMessageBox box(QMessageBox::Question, "FUP", QString(), QMessageBox::NoButton, this);
    box.setText(tr("%n scrcpy window(s) opened from FUP are still open.", "quit.windows", running));
    box.setInformativeText(tr("What do you want to do with them?", "quit.question"));
    QPushButton *terminate = box.addButton(tr("End them", "quit.end"), QMessageBox::DestructiveRole);
    QPushButton *keep = box.addButton(tr("Keep them", "quit.keep"), QMessageBox::AcceptRole);
    QPushButton *cancel = box.addButton(tr("Cancel", "quit.cancel"), QMessageBox::RejectRole);
    box.setDefaultButton(cancel);
    box.setEscapeButton(cancel);
    native_dialogs::exec(&box);
    if (box.clickedButton() == terminate) {
        for (Device *dev : devs)
            dev->killScrcpy();
        quitting = true;
        return true;
    }
    if (box.clickedButton() == keep) {
        for (Device *dev : devs)
            dev->releaseScrcpy();
        quitting = true;
        return true;
    }
    return false;
}

// Phones adb can reach right now (a phone known only over the network has no adb to install with).
QList<Device *> MainWindow::installTargets() const
{
    QList<Device *> targets;
    if (devicesManager == nullptr)
        return targets;
    for (Device *dev : devicesManager->allDevices()) {
        // A phone linked only over FUP Wi-Fi is offered too: choosing it opens the adb connection help.
        if (dev != nullptr && dev->online() && ((dev->adbPresent() && !dev->isRemote()) || dev->commandChannelUp()))
            targets.append(dev);
    }
    return targets;
}

namespace {
// Started with the program: the wait for phones only applies to the first seconds of a run.
QElapsedTimer &runClock()
{
    static QElapsedTimer clock = []() { QElapsedTimer t; t.start(); return t; }();
    return clock;
}
const bool g_runClockStarted = (runClock(), true);
} // namespace

void MainWindow::installFilesWhenSettled(const QStringList &paths, int attempt)
{
    constexpr int kMaxAttempts = 5;   // one per second
    int known = 0;
    if (devicesManager != nullptr) {
        for (Device *dev : devicesManager->allDevices()) {
            if (dev != nullptr && !dev->nulled())
                ++known;
        }
    }
    if (attempt < kMaxAttempts && runClock().elapsed() < 25000 && known > installTargets().size()) {
        if (attempt == 0)
            showTrayInfo(tr("Looking for devices...", "splash.phones"));
        QTimer::singleShot(1000, this, [this, paths, attempt]() { installFilesWhenSettled(paths, attempt + 1); });
        return;
    }
    installFiles(paths);
}

void MainWindow::installFiles(const QStringList &paths)
{
    const QStringList files = ApkInstaller::filterInstallable(paths);
    if (files.isEmpty()) {
        showTrayInfo(tr("Nothing to install: FUP installs .apk and .aab files.", "apk.msg.nothing"), true);
        return;
    }
    const QList<Device *> targets = installTargets();
    if (targets.isEmpty()) {
        showTrayInfo(tr("No phone is connected. Connect one with USB debugging on to install apps.", "apk.msg.no_device"), true);
        return;
    }
    const QString what = files.size() == 1 ? QFileInfo(files.first()).fileName()
                                           : tr("%n file(s)", "apk.files", files.size());
    // Always ask where to install, even with a single phone: an install must never go to a phone by default.
    QList<device_picker::Entry> entries;
    const qreal dpr = devicePixelRatioF();
    for (Device *dev : targets) {
        device_picker::Entry entry;
        entry.id = dev->id();
        entry.name = deviceDisplayName(dev->id());
        entry.detail = (dev->isRemote() || transportOf(dev->adbSerial()) == QLatin1String("tcp"))
                           ? tr("Wi-Fi", "apk.transport.wifi")
                           : tr("USB", "apk.transport.usb");
        entry.icon = deviceIcon(dev->id(), 56, dpr);
        entries.append(entry);
    }
    const device_picker::Mode mode = device_picker::modeFromSetting(
        config.uiSetting(QStringLiteral("install/pickerMode"), QStringLiteral("list")).toString());
    device_picker::show(this, tr("Install %1 on...", "apk.pick.title").arg(what), entries, mode, QCursor::pos(),
                        [this, files](const QString &id) {
        Device *dev = devicesManager != nullptr ? devicesManager->get(id) : nullptr;
        if (dev == nullptr)
            return;
        enqueueInstall(dev, files);   // over adb, or over Wi-Fi when the phone has no adb link
    });
}

void MainWindow::enqueueInstall(Device *device, const QStringList &files)
{
    if (device == nullptr)
        return;
    if (apkInstaller == nullptr) {
        apkInstaller = new ApkInstaller(this);
        connect(apkInstaller, &ApkInstaller::started, this, [this](const QString &file, const QString &deviceName) {
            notifyInstall(tr("Installing %1 on %2...", "apk.msg.installing").arg(file, deviceName), QString(), false);
        });
        connect(apkInstaller, &ApkInstaller::progress, this, [this](const QString &, const QString &stage, int percent) {
            if (installProgress != nullptr)
                installProgress->setStage(installRowId, stage, percent);
        });
        connect(apkInstaller, &ApkInstaller::finished, this, &MainWindow::onInstallFinished);
    }
    if (installProgress == nullptr)
        installProgress = new InstallProgressDialog(this);
    const QString deviceName = deviceDisplayName(device->id());
    for (const QString &file : files) {
        const int row = installProgress->addJob(QFileInfo(file).fileName(), deviceName);
        installQueue.append({QPointer<Device>(device), file, row});
    }
    startNextInstall();
}

void MainWindow::installOverWifi(Device *device, const QString &file)
{
    const QString name = QFileInfo(file).fileName();
    const QString deviceName = deviceDisplayName(device->id());
    QPointer<Device> guard(device);
    auto *state = new QObject(this);   // owns the connections of this one install
    auto finish = [this, state, name, deviceName](bool ok, const QString &error, const QString &detail) {
        ApkInstaller::Result r;
        r.file = name;
        r.deviceName = deviceName;
        r.ok = ok;
        r.error = error;
        r.detail = detail;
        state->deleteLater();
        onInstallFinished(r);
    };
    if (file.endsWith(QLatin1String(".aab"), Qt::CaseInsensitive)) {
        finish(false, tr("A bundle (.aab) needs an adb connection to be adapted to the phone. Connect the phone with adb or install an .apk.",
                         "apk.err.wifi_bundle"), QString());
        return;
    }
    if (installProgress != nullptr)
        installProgress->setStage(installRowId, QStringLiteral("build"), -1);
    PackageShare::instance().share(file, [this, guard, state, finish, name](bool ok, const PackageShare::Info &info) {
        if (guard.isNull() || !ok) {
            finish(false, tr("The file could not be read.", "apk.err.bad_file"), QString());
            return;
        }
        const QString shareId = info.id;
        // Progress while the phone downloads, then the state the phone reports.
        connect(&PackageShare::instance(), &PackageShare::progress, state, [this, shareId](const QString &id, qint64 sent, qint64 total) {
            if (id == shareId && total > 0 && installProgress != nullptr)
                installProgress->setStage(installRowId, QStringLiteral("push"), int(sent * 100 / total));
        });
        connect(guard.data(), &Device::installStateChanged, state,
                [this, shareId, finish](const QString &share, const QString &st, const QString &error) {
            if (share != shareId)
                return;
            if (st == QLatin1String("done")) {
                PackageShare::instance().unshare(shareId);
                finish(true, QString(), QString());
            } else if (st == QLatin1String("failed")) {
                PackageShare::instance().unshare(shareId);
                QString text = error == QLatin1String("needs_permission")
                                   ? tr("Allow FUP on the phone to install apps (a notification opens that setting), then try again.", "apk.err.wifi_permission")
                                   : error == QLatin1String("checksum")
                                         ? tr("The file arrived damaged. Try again.", "apk.err.wifi_checksum")
                                         : tr("The phone could not install it.", "apk.err.wifi_failed");
                finish(false, text, error);
            } else if (st == QLatin1String("needs_overlay")) {
                showTrayInfo(tr("Open the FUP notification on the phone to confirm. Allow FUP to \"display over other apps\" and the install dialog opens by itself.", "apk.msg.wifi_overlay"), true);
            } else if (st == QLatin1String("confirm") && installProgress != nullptr) {
                installProgress->setStage(installRowId, QStringLiteral("install"), -1);
            }
        });
        QJsonObject fields;
        fields.insert("share", info.id);
        fields.insert("size", double(info.size));
        fields.insert("sha256", info.sha256);
        fields.insert("name", name.left(120));
        guard->sendCommand(QStringLiteral("install_package"), fields, [this, shareId, finish](const Device::CommandResult &result) {
            if (result.ok)
                return;   // accepted: the state events follow
            PackageShare::instance().unshare(shareId);
            finish(false, result.error == QLatin1String("needs_permission")
                              ? tr("Allow FUP on the phone to install apps (a notification opens that setting), then try again.", "apk.err.wifi_permission")
                              : tr("The phone did not accept the file (%1). Update the FUP app on the phone.", "apk.err.wifi_refused").arg(result.error),
                   result.detail);
        }, 15000);
    });
}

void MainWindow::startNextInstall()
{
    if (installRunning)
        return;
    while (!installQueue.isEmpty()) {
        const InstallJob job = installQueue.takeFirst();
        if (job.device.isNull() || !job.device->online()) {
            // The phone went away while the file waited.
            if (installProgress != nullptr)
                installProgress->setFinished(job.rowId, false, tr("The phone is no longer connected.", "apk.progress.gone"), QString());
            continue;
        }
        installRunning = true;
        installRowId = job.rowId;
        if (installProgress != nullptr)
            installProgress->setRunning(job.rowId);
        // FUP_FORCE_WIFI_INSTALL=1: development aid, uses the Wi-Fi path on a phone that has adb too.
        if (job.device->isRemote() || qEnvironmentVariableIsSet("FUP_FORCE_WIFI_INSTALL")) {
            installOverWifi(job.device.data(), job.file);
            return;
        }
        apkInstaller->install(config.adbPath(), job.device->adbSerial(), deviceDisplayName(job.device->id()), job.file);
        return;
    }
}

// System notification of an install step ("avisos"): the native one when macOS allows it, else the tray.
void MainWindow::notifyInstall(const QString &title, const QString &body, bool error)
{
    if (macNotifications != nullptr && macNotifications->permission() == MacNotifications::Permission::Allowed) {
        macNotifications->post(QStringLiteral("fup.install.") + QString::number(QDateTime::currentMSecsSinceEpoch()),
                               title, QStringLiteral("FUP"), body, QStringLiteral("fup.install"), 0,
                               QStringLiteral(":/icon_mac"), {}, false);
        return;
    }
    if (tray != nullptr)
        tray->showMessage(title, body.isEmpty() ? QStringLiteral("FUP") : body,
                          error ? QSystemTrayIcon::Warning : QSystemTrayIcon::Information, error ? 8000 : 5000);
    else
        showTrayInfo(title, error);
}

void MainWindow::onInstallFinished(const ApkInstaller::Result &result)
{
    installRunning = false;
    // The progress window is the main feedback (it opens by itself, also when FUP's window is
    // hidden); the tray message stays as a second channel.
    if (installProgress != nullptr)
        installProgress->setFinished(installRowId, result.ok, result.error, result.errorCode, result.detail);
    if (result.ok)
        notifyInstall(tr("%1 installed on %2.", "apk.msg.installed").arg(result.file, result.deviceName), QString(), false);
    else
        notifyInstall(tr("Could not install %1 on %2.", "apk.msg.failed").arg(result.file, result.deviceName), result.error, true);
    startNextInstall();
}

void MainWindow::handleLaunchRequest(QString deviceId, QString pkgId){
    if (!Device::isValidPackageId(pkgId)) {
        qWarning() << "ignoring fup:// launch with invalid package id" << pkgId;
        return;
    }
    // Clear first: selecting the device re-enters launchersSetSlot, which retries the pending one.
    pendingLaunch = PendingLaunch();
    if (tryLaunch(deviceId, pkgId))
        return;
    // FUP may have just been started by the click: the phone pushes its launcher list a bit
    // later, so keep one request for a short while instead of failing at once.
    qWarning() << "fup:// launch not ready yet (unknown device or package):" << deviceId << pkgId;
    pendingLaunch.deviceId = deviceId;
    pendingLaunch.pkgId = pkgId;
    pendingLaunch.age.start();
}

// identity = deviceId + "/" + key (see NotificationHelper); a v1 phone has no key ("legacy:").
QString MainWindow::notificationKeyFrom(const QString &deviceId, const QString &identity)
{
    const QString prefix = deviceId + QLatin1Char('/');
    if (deviceId.isEmpty() || !identity.startsWith(prefix))
        return QString();
    const QString rest = identity.mid(prefix.size());
    return rest.startsWith(QLatin1String("legacy:")) ? QString() : rest;
}

// After the app window is up, fires the content intent of the notification on the display of that
// window: the app opens the chat/order/link the notification points to, inside scrcpy.
void MainWindow::openNotificationContent(Device *device, const QString &pkgId, const QString &key)
{
    if (device == nullptr || key.isEmpty() || device->isRemote())
        return;
    QPointer<Device> dev(device);
    auto send = [dev, key](int displayId) {
        if (dev.isNull())
            return;
        dev->openNotification(key, displayId, [](const Device::CommandResult &result) {
            // Not fatal: the app window is open anyway (old companion, notification already gone...).
            if (!result.ok)
                qWarning() << "notification content not opened:" << result.error;
        });
    };
    if (!config.coherenceEnabled(device->id())) {
        // The app opens on the mirrored main screen of the phone.
        QTimer::singleShot(1500, this, [send]() { send(0); });
        return;
    }
    const int existing = device->virtualDisplayId(pkgId);
    if (existing > 0) {
        send(existing);
        return;
    }
    // The window was just started: wait for scrcpy to report its display, then let the app's own
    // launch settle so its first screen does not cover the content.
    auto *holder = new QObject(this);
    auto fired = std::make_shared<bool>(false);
    connect(device, &Device::virtualDisplayReady, holder, [holder, pkgId, send, fired](QString pkg, int displayId) {
        if (pkg != pkgId || *fired)
            return;
        *fired = true;
        QTimer::singleShot(1200, holder, [holder, send, displayId]() {
            send(displayId);
            holder->deleteLater();
        });
    });
    QTimer::singleShot(20000, holder, &QObject::deleteLater);
}

void MainWindow::openAppFromNotification(const QString &deviceId, const QString &pkgId, const QString &key){
    Device *device = deviceId.isEmpty() ? nullptr : devicesManager->get(deviceId);
    if (device == nullptr) {
        showControlCenter();
        return;
    }
    bool launchable = false;
    if (Device::isValidPackageId(pkgId)) {
        foreach (LauncherInfo *info, device->launchers()) {
            if (info->pkgId == pkgId) {
                launchable = true;
                break;
            }
        }
    }
    if (launchable) {
        handleLaunchRequest(deviceId, pkgId);
        openNotificationContent(device, pkgId, key);
        return;
    }
    showControlCenter();
    enterDevice(deviceId);
}

void MainWindow::drainNotifierInbox(){
    if (macNotifications != nullptr)
        macNotifications->drainNotifierInbox();
}

void MainWindow::parceReceivedMessage(quint32 instanceId, QByteArray message){
    Q_UNUSED(instanceId)
    Application *application = qobject_cast<Application *>(QCoreApplication::instance());
    if (application == nullptr)
        return;
    // Same parser and rate limit as the macOS QFileOpenEvent path; invalid input is ignored.
    application->handleLaunchMessage(message);
}

void MainWindow::retryPendingLaunch(){
    if (pendingLaunch.deviceId.isEmpty())
        return;
    if (!pendingLaunch.age.isValid() || pendingLaunch.age.elapsed() > 20000) {
        qWarning() << "dropping expired fup:// launch" << pendingLaunch.pkgId;
        pendingLaunch = PendingLaunch();
        return;
    }
    const PendingLaunch request = pendingLaunch;
    // Clear first: tryLaunch must not be able to re-enter through the device combo box.
    pendingLaunch = PendingLaunch();
    if (!tryLaunch(request.deviceId, request.pkgId))
        pendingLaunch = request;  // keeps the original age, so it still expires
}

void MainWindow::showTrayInfo(const QString &text, bool isError){
    if (deviceCenter && deviceCenter->isVisible())
        deviceCenter->setStatusMessage(text);
    if (isVisible() && !isMinimized()) {
        statusBar()->showMessage(text, isError ? kErrorMessageMs : kMessageMs);
        return;
    }
    tray->showMessage("FUP", text, QSystemTrayIcon::Information, 5000);
}

void MainWindow::createNativeLaunchers(){
    createLaunchersFor(currentDeviceId);
}

void MainWindow::removeNativeLaunchers(){
    removeLaunchersFor(currentDeviceId);
}

void MainWindow::createLaunchersFor(const QString &deviceId){
    Device *device = deviceId.isEmpty() ? nullptr : devicesManager->get(deviceId);
    if (device == nullptr || !nativeLaunchers) {
        showTrayInfo(tr("Connect the device to use this", "cc.tip.offline"));
        return;
    }
    prepareNativeNames(deviceId);
    const QString name = deviceDisplayName(deviceId);
    QList<NativeLauncherSpec> apps;
    foreach (LauncherInfo *info, device->launchers()) {
        if (!Device::isValidPackageId(info->pkgId))
            continue;
        NativeLauncherSpec spec;
        spec.pkgId = info->pkgId;
        spec.label = info->label;
        spec.iconPath = Defs::localIconsPath(device->id()) + info->pkgId;
        spec.deviceName = name;
        apps.append(spec);
    }
    if (apps.isEmpty()) {
        showTrayInfo(tr("There are no phone apps to create launchers for.", "launcher.msg.no_apps"));
        return;
    }
    const NativeLauncherResult r = nativeLaunchers->createLaunchers(device->id(), apps);
    if (r.succeeded > 0)
        applyFolderIcons(device->id());
    showTrayInfo(tr("Launchers created: %1, failed: %2.%3", "launcher.msg.created_all")
                     .arg(r.succeeded).arg(r.failed)
                     .arg(r.errorText.isEmpty() ? QString() : " " + r.errorText), r.failed > 0);
    refreshLauncherMarks();
}

void MainWindow::removeLaunchersFor(const QString &deviceId){
    if (deviceId.isEmpty() || !nativeLaunchers) {
        showTrayInfo(tr("Connect the device to use this", "cc.tip.offline"));
        return;
    }
    const NativeLauncherResult r = nativeLaunchers->removeLaunchers(deviceId);
    showTrayInfo(tr("Launchers removed: %1, failed: %2.", "launcher.msg.removed_all")
                     .arg(r.succeeded).arg(r.failed), r.failed > 0);
    refreshLauncherMarks();
}

void MainWindow::scrcpyFailedSlot(Device *device, QString pkgid, QString output){
    if (device == nullptr || device != currentDevice())
        return;
    if (pkgid == Defs::ActionAudio || pkgid == Defs::ActionCallAudio)
        return;
    // A phone that locked again stops scrcpy: that is not an error of scrcpy, tell the user to unlock.
    QPointer<MainWindow> self(this);
    QPointer<Device> guard(device);
    withLockState(device, [self, guard, output](bool locked) {
        if (self.isNull() || guard.isNull())
            return;
        // The scrcpy output can echo text from the phone: show it as plain text.
        auto *box = new QMessageBox(locked ? QMessageBox::Information : QMessageBox::Critical,
                                    locked ? tr("Phone locked", "launch.locked.title") : QStringLiteral("Error"),
                                    QString(), QMessageBox::Ok, self.data());
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->setTextFormat(Qt::PlainText);
        if (locked)
            box->setText(tr("%1 is locked. Unlock it and open the app again.", "launch.locked.again")
                             .arg(self->deviceDisplayName(guard->id())));
        else
            box->setText(tr("scrcpy could not start on %1", "scrcpy.failed").arg(guard->id()) +
                         (output.isEmpty() ? QString() : ":\n\n" + output));
        native_dialogs::open(box);
    });
}

void MainWindow::diconectDevice(QString id){
    const auto refresh = qScopeGuard([this, id] {
        scheduleStateRefresh();
        refreshCenterDevice(id);
        refreshLaunchpadIdentity(id);
    });
    unhookDevice(id);
    const bool wasCurrent = currentDeviceId == id;
    devicesManager->diconectDevice(id);
    {
        const QSignalBlocker blocker(ui->devices);
        int index = 0;
        for (; index < ui->devices->count(); index++) {
            if(ui->devices->itemData(index) == id){
                ui->devices->removeItem(index);
                break;
            }
        }
    }
    if(wasCurrent){
        launchersClearredSlot(id);
        currentDeviceId.clear();
        ui->actionCast_main_screen->setChecked(false);
        ui->actionCast_virtual_desktop_size_screen->setChecked(false);
        ui->actionSound->setChecked(false);
        if (ui->devices->count() > 0) {
            currentDeviceId = ui->devices->itemData(0).toString();
            ui->devices->setCurrentIndex(0);
        }
    }
}

Device* MainWindow::currentDevice(){
    if (currentDeviceId.isEmpty() || devicesManager == nullptr)
        return nullptr;
    return devicesManager->get(currentDeviceId);
}

void MainWindow::on_devices_activated(int index)
{
    on_devices_currentIndexChanged(index);
}


void MainWindow::on_actionCast_main_screen_toggled(bool v)
{
    Device *device = currentDevice();
    if (device == nullptr)
        return;
    if(v){
        device->runScrcpy(Defs::ActionMainScreen);
    }else{
        device->stopScrcpy(Defs::ActionMainScreen);
    }
}



void MainWindow::on_actionCast_virtual_desktop_size_screen_toggled(bool v)
{
    Device *device = currentDevice();
    if (device == nullptr)
        return;
    if(v){
        device->runScrcpy(Defs::ActionVirtualDesktop, "Desktop");
    }else{
        device->stopScrcpy(Defs::ActionVirtualDesktop);
    }
}

void MainWindow::on_actionSound_toggled(bool v) {
    // The tooltip names the next action (the toolbar button has no label).
    ui->actionSound->setToolTip(v ? tr("Stop casting audio", "act.sound.stop.tip")
                                  : tr("Cast audio", "act.sound.tip"));
    Device *device = currentDevice();
    if (device == nullptr)
        return;
    if (v) {
        device->castAudioStart();
    } else {
        device->castAudioStop();
    }
}

void MainWindow::on_actionClear_cache_triggered() {
    // Only the icon cache of the current device. Never the cache root.
    Device *device = currentDevice();
    if (device == nullptr || currentDeviceId.isEmpty())
        return;
    const QString iconsDir = QDir::cleanPath(Defs::localIconsPath(currentDeviceId));
    const QString root = QDir::cleanPath(Defs::localPath(QString()));
    if (!iconsDir.startsWith(root + "/") || !iconsDir.endsWith("/icons"))
        return;
    if (!QDir(iconsDir).removeRecursively())
        qWarning() << "could not remove the icon cache of the device";
    Defs::ensurePrivateDir(iconsDir);
    // The phone sends the launchers and their icons again.
    requestAction(Defs::KEY_GET_LAUNCHERS);
}

void MainWindow::requestLoadDevices() { emit reloadDevices(); }

void MainWindow::on_actionSettings_triggered() {
    // Global settings of the app (one window for all devices).
    ConfigDialog configDlg(this);
    if(configDlg.exec()){
        config.load();
        if (macNotifications != nullptr)
            macNotifications->setSoundEnabled(config.uiSetting(QStringLiteral("ui/notificationSound"), true).toBool());
    }
}

void MainWindow::on_actionAbout_triggered()
{
    native_dialogs::about(this, tr("About FUP", "about.title"),
                       tr("FUP shows your Android phone's notifications, calls and apps on this computer.",
                          "about.body") + QStringLiteral("\n\n") + tr("Version %1", "about.version")
                           .arg(QCoreApplication::applicationVersion()));
}

void MainWindow::on_actionExit_triggered()
{
    // Same path as the tray entry: ask what to do with the open scrcpy windows first.
    if (confirmQuit())
        qApp->quit();
}

void MainWindow::updateNotifStatus(){
    Device* dev = currentDevice();
    if(dev == nullptr)
        return;
    bool allowed =  dev->allowedAccessNotif();
    bool notifHere = dev->notifHere;
    ui->actionNotifications->setChecked(notifHere && allowed);

    ui->actionNotifications->setIcon(QIcon(
        allowed?
            ":/imgs/notif_on.png":
            ":/imgs/notif_warn.png"
        )
                                     );
    ui->actionNotifications->setToolTip(allowed ? tr("Notifications", "act.notifications")
                                                : tr("Notifications (the phone has not granted access)",
                                                     "act.notifications.warn.tip"));
}


void MainWindow::on_actionNotifications_triggered(bool checked)
{
    QPointer<Device> device = currentDevice();
    if (device.isNull())
        return;
    device->notifHere = !device->notifHere;
    updateNotifStatus();
    if(!device->allowedAccessNotif() && checked &&
        (native_dialogs::question(this, tr("Notification service", "notif.service.title"),
                               tr("To use this you need to allow notification access on your device. Open the setting now?",
                                  "notif.service.body")))){

        //"com.android.settings/.Settings$NotificationListenerSettingsActivity";

        QWidget w;
        w.setProperty(Defs::KEY_GET_PACKAGES.toUtf8(), "com.android.settings");
        w.setProperty(Defs::KEY_GET_LAUNCHERS.toUtf8(), "com.android.settings.Settings/$NotificationListenerSettingsActivity");
        w.setProperty(Defs::KEY_GET_LABEL.toUtf8(), "Allow Notifications Access");
        w.setProperty("deviceId", currentDeviceId);
        onAppClick(&w);
        if (!device.isNull() && currentDevice() == device.data())
            device->requestNotificationsAccess();
        return;
    }
}

// ---------------------------------------------------------------------------------------------
// Notification popups, calls and pairing status
// ---------------------------------------------------------------------------------------------

void MainWindow::setupPopupUi()
{
    stack = new NotificationStack(&config, this);
    stack->setInfoProvider([this](Device *device, const NotificationHelper::Entry &entry) {
        NotificationCard::Info info;
        info.appName = notificationAppLabel(device, entry.pkgId);
        const int knownCount = profiles != nullptr ? profiles->knownDeviceIds().size() : 0;
        const int connectedCount = devicesManager != nullptr ? devicesManager->allDevices().size() : 0;
        if (knownCount >= 2 || connectedCount >= 2)
            info.deviceName = deviceDisplayName(device->id());
        return info;
    });
    // Development aid: FUP_SKIN_SNAPSHOT_DIR=<dir> writes a PNG of every notification skin and exits.
    const QString snapshotDir = qEnvironmentVariable("FUP_SKIN_SNAPSHOT_DIR");
    if (!snapshotDir.isEmpty() && QDir::isAbsolutePath(snapshotDir)) {
        QTimer::singleShot(1500, this, [snapshotDir]() {
            NotificationStack::snapshotSkins(snapshotDir);
            ConfigDialog::snapshotPages(snapshotDir);
            {   // The onboarding page of the right-click menu entry.
                OnboardingDialog onboarding(nullptr, OnboardingDialog::FileMenuPageId);
                onboarding.show();
                QCoreApplication::processEvents();
                onboarding.grab().save(snapshotDir + QStringLiteral("/onboarding_filemenu.png"));
                onboarding.hide();
            }
            qApp->quit();
        });
    }
    // Development aid: FUP_PHONE_ACTION="<device id>:<package>:<action>" runs an app action after startup.
    const QStringList phoneAction = qEnvironmentVariable("FUP_PHONE_ACTION").split(QLatin1Char(':'));
    if (phoneAction.size() == 3) {
        QTimer::singleShot(25000, this, [this, phoneAction]() {
            phoneAppAction(phoneAction.at(0), phoneAction.at(1), phoneAction.at(2));
        });
    }
    // Development aid: FUP_ONBOARDING_PREVIEW=<page id> shows that onboarding page (not modal).
    const QString onboardingPreview = qEnvironmentVariable("FUP_ONBOARDING_PREVIEW");
    if (!onboardingPreview.isEmpty()) {
        QTimer::singleShot(3000, this, [onboardingPreview]() {
            auto *wizard = new OnboardingDialog(nullptr, OnboardingDialog::PageId(onboardingPreview.toInt()));
            wizard->setAttribute(Qt::WA_DeleteOnClose);
            wizard->show();
        });
    }
    // Development aid: FUP_PICKER_PREVIEW=list|icons shows the phone picker with sample phones.
    const QString pickerPreview = qEnvironmentVariable("FUP_PICKER_PREVIEW");
    if (!pickerPreview.isEmpty()) {
        QTimer::singleShot(3000, this, [this, pickerPreview]() {
            QList<device_picker::Entry> entries;
            const QStringList names = {QStringLiteral("Redmi Note 11 Pro 5G"), QStringLiteral("Pixel 8"),
                                       QStringLiteral("Emulator 5554")};
            const QStringList details = {QStringLiteral("USB"), QStringLiteral("Wi-Fi"), QStringLiteral("USB")};
            QPixmap icon(QStringLiteral(":/phone"));
            for (int i = 0; i < names.size(); ++i)
                entries.append({QString::number(i), names.at(i), details.at(i), icon});
            device_picker::show(this, tr("Install %1 on...", "apk.pick.title").arg(QStringLiteral("app-debug.apk")),
                                entries, device_picker::modeFromSetting(pickerPreview), QPoint(500, 300), [](const QString &) {});
        });
    }
    // Development aid: FUP_SKIN_PREVIEW=<skin id> shows the sample popup of that skin at startup.
    const QString previewSkin = qEnvironmentVariable("FUP_SKIN_PREVIEW");
    if (!previewSkin.isEmpty())
        QTimer::singleShot(3000, this, [this, previewSkin]() { stack->showPreview(previewSkin); });
    ConfigDialog::setUpdateHook([this]() { checkAppForUpdates(false); });
    // Once a day, quietly, a while after start (the phones and the window come first).
    QTimer::singleShot(30000, this, [this]() {
        if (!config.uiSetting("updates/appAuto", true).toBool())
            return;
        const qint64 last = config.uiSetting("updates/appLastCheck", 0).toLongLong();
        if (QDateTime::currentSecsSinceEpoch() - last < 24 * 3600)
            return;
        checkAppForUpdates(true);
    });
    ConfigDialog::setPreviewHook([this](const QString &skin) { stack->showPreview(skin); });
    connect(stack, &NotificationStack::openRequested, this,
            [this](const QString &deviceId, const QString &pkgId, const QString &key) {
        openAppFromNotification(deviceId, pkgId, key);
    });
    stack->setAnchorWindow(this);

    // Tray rows: status rows (added per device), then the two popup items.
    showNotificationsAction = new QAction(tr("Show notifications", "ui.show_notifications"), trayMenu);
    connect(showNotificationsAction, &QAction::triggered, this, [this]() { stack->showAll(); });
    pauseNotificationsAction = new QAction(tr("Pause notification popups", "ui.popups.pause"), trayMenu);
    pauseNotificationsAction->setCheckable(true);
    pauseNotificationsAction->setChecked(config.uiSetting("ui/popupsPaused", false).toBool());
    connect(pauseNotificationsAction, &QAction::toggled, this, &MainWindow::applyPauseState);
    callPermissionsAction = new QAction(tr("Call permissions...", "call.perm.menu"), trayMenu);
    connect(callPermissionsAction, &QAction::triggered, this,
            [this]() { showCallPermissionDialog(currentDevice()); });
    QAction *separator = new QAction(trayMenu);
    separator->setSeparator(true);
    applyPauseState(pauseNotificationsAction->isChecked());
}

void MainWindow::applyPauseState(bool paused)
{
    config.setUiSetting("ui/popupsPaused", paused);
    // Hint on the tray icon: no popups or tray messages while paused.
    tray->setToolTip(paused ? tr("Pause notification popups", "ui.popups.pause") : QString());
}

void MainWindow::hookDevice(Device *dev)
{
    if (dev->property("uiHooked").toBool())
        return;
    dev->setProperty("uiHooked", true);
    const QString id = dev->id();

    connect(dev, &Device::notificationPosted, this,
            [this, dev](const NotificationHelper::Entry &entry, bool isUpdate) {
        autoCopyOtp(dev, entry, isUpdate);
        if (entry.tray) {
            lastTrayDevice = dev->id();
            lastTrayPkg = entry.pkgId;
            lastTrayKey = entry.key;
            lastTrayAge.start();
        }
        if (macNotifications != nullptr
                && config.notificationStyle() == QLatin1String("system")) {
            if (entry.native) {
                deliverNative(dev, entry);
            } else {
                auto it = nativeEntries.find(entry.identity);
                if (it != nativeEntries.end()) {
                    it->device = dev;
                    it->entry = entry;
                }
            }
            return;
        }
        stack->post(dev, entry);
    });
    // The phone just linked over FUP Wi-Fi: try adb over Wi-Fi at once too (the 15 s tick only retries).
    connect(dev, &Device::helloReceived, this, [this, id]() {
        // A fresh link ignores the backoff of earlier failures (the phone may be on another network now).
        QTimer::singleShot(500, this, [this, id]() {
            autoAdb[id].next = QDateTime();
            tryAdbWifi(id, false);
        });
    });
    connect(dev, &Device::notificationRemoved, stack, &NotificationStack::remove);
    connect(dev, &Device::notificationRemoved, this, [this](const QString &identity) {
        if (macNotifications != nullptr)
            macNotifications->remove(identity);
        nativeEntries.remove(identity);
        otpCopied.remove(identity);
    });
    connect(dev, &Device::wallpaperChanged, this, [this, id]() {
        refreshCenterDevice(id);
        refreshDeviceView();
        refreshLaunchpadIdentity(id);
    });

    auto *popup = new CallPopup(dev, &config, stack);
    callPopups.insert(id, popup);
    connect(dev, &QObject::destroyed, popup, &QObject::deleteLater);
    connect(popup, &CallPopup::permissionPromptRequested, this, [this, dev]() { showCallPermissionDialog(dev); });
    connect(popup, &CallPopup::missedCallExpired, this,
            [this, dev](const NotificationHelper::Entry &entry) { stack->post(dev, entry); });

    connect(dev, &Device::pairingChanged, this, [this, dev, id]() {
        updateTrayStatus(dev);
        refreshCenterDevice(id);
        maybePromptCallPermissions(dev);
    });
    connect(dev, &Device::helloReceived, this, [this, dev, id]() {
        helloSeen.insert(id);
        refreshCenterDevice(id);
        maybePromptCallPermissions(dev);
    });
    updateTrayStatus(dev);
}

void MainWindow::unhookDevice(const QString &deviceId)
{
    Device *dev = devicesManager != nullptr ? devicesManager->get(deviceId) : nullptr;
    if (dev != nullptr)
        stack->clearDevice(dev);
    if (CallPopup *popup = callPopups.take(deviceId)) {
        popup->hide();
        popup->deleteLater();
    }
    if (QAction *action = trayStatusActions.take(deviceId)) {
        trayMenu->removeAction(action);
        action->deleteLater();
    }
    refreshCallPopupNames();
}

void MainWindow::updateTrayStatus(Device *dev)
{
    if (dev == nullptr)
        return;
    QAction *action = trayStatusActions.value(dev->id(), nullptr);
    if (action == nullptr) {
        action = new QAction(trayMenu);
        action->setEnabled(false);
        trayStatusActions.insert(dev->id(), action);
        trayMenu->insertAction(trayShowAction, action);
    }
    // Same line as DeviceStatusWidget::trayLine, but with the name the user gave the phone.
    QString name = popup_style::sanitizePlain(deviceDisplayName(dev->id()), 60);
    name.replace(QLatin1Char('&'), QLatin1String("&&"));
    action->setText(QCoreApplication::translate("DeviceStatusWidget", "%1 - %2", "pair.line")
                        .arg(name, DeviceStatusWidget::describe(dev).label));
    action->setIcon(QIcon(DeviceStatusWidget::describe(dev).iconPath));
    if (dev->id() == currentDeviceId)
        refreshStatusStrip();
}

void MainWindow::refreshStatusStrip()
{
    if (statusStrip != nullptr)
        statusStrip->setDevice(currentDevice());
}

void MainWindow::refreshCallPopupNames()
{
    const bool several = callPopups.size() > 1;
    for (CallPopup *popup : qAsConst(callPopups))
        popup->setShowDeviceName(several);
}

void MainWindow::maybePromptCallPermissions(Device *dev)
{
    if (dev == nullptr || dev->pairingState() != Device::PairingState::Paired)
        return;
    if (!CallPermissionDialog::shouldPrompt(dev, &config))
        return;
    showCallPermissionDialog(dev);
}

void MainWindow::showCallPermissionDialog(Device *dev)
{
    if (dev == nullptr)
        return;
    auto *dialog = new CallPermissionDialog(dev, &config, this);
    QPointer<Device> guard(dev);
    connect(dialog, &CallPermissionDialog::granted, this, [guard]() {
        // Make the app reopen its connection so it reports its capabilities again.
        if (guard)
            guard->sendWake();
    });
    dialog->show();
    dialog->raise();
}

// ---------------------------------------------------------------------------------------------
// Main window layout (design section 4): header, search, grid, empty states, keyboard
// ---------------------------------------------------------------------------------------------

// ---------------------------------------------------------------------------------------------
// Device profiles, control center, Home windows, tools and setup wizard
// ---------------------------------------------------------------------------------------------

QString MainWindow::notificationAppLabel(Device *device, const QString &pkgId) const
{
    if (device != nullptr) {
        const QSet<LauncherInfo *> apps = device->launchers();
        for (LauncherInfo *info : apps) {
            if (info != nullptr && info->pkgId == pkgId && !info->label.isEmpty())
                return info->label;
        }
    }
    return pkgId;
}

void MainWindow::autoCopyOtp(Device *dev, const NotificationHelper::Entry &entry, bool isUpdate)
{
    Q_UNUSED(isUpdate)
    constexpr qint64 kFreshMs = 2 * 60 * 1000;
    if (dev == nullptr || !OtpDetector::shouldAutoCopy(entry.otp.confidence) || entry.otp.code.isEmpty()
            || entry.ongoing || !config.otpAutoCopy(dev->id()))
        return;
    // Only a notification that has just been posted: replays after a reconnect are not copied.
    if (entry.postTime <= 0 || QDateTime::currentMSecsSinceEpoch() - entry.postTime > kFreshMs)
        return;
    // The same code in an updated notification is copied once. Kept in memory only.
    if (otpCopied.value(entry.identity) == entry.otp.code)
        return;
    otpCopied.insert(entry.identity, entry.otp.code);
    if (otpCopied.size() > 256)
        otpCopied.remove(otpCopied.begin().key());
    QGuiApplication::clipboard()->setText(entry.otp.code);
}

void MainWindow::deliverNative(Device *device, const NotificationHelper::Entry &entry)
{
    if (macNotifications == nullptr || device == nullptr)
        return;
    NativeEntry native;
    native.device = device;
    native.entry = entry;
    nativeEntries.insert(entry.identity, native);

    const QString appLabel = notificationAppLabel(device, entry.pkgId);
    QString subtitle = appLabel;
    const int knownCount = profiles != nullptr ? profiles->knownDeviceIds().size() : 0;
    const int connectedCount = devicesManager != nullptr ? devicesManager->allDevices().size() : 0;
    if (knownCount >= 2 || connectedCount >= 2)
        subtitle = QStringLiteral("%1 · %2").arg(appLabel, deviceDisplayName(device->id()));
    QString title = entry.pkgName.trimmed();
    if (title.isEmpty())
        title = !appLabel.isEmpty() ? appLabel : entry.pkgId;
    QString iconPath = Defs::safeIconFile(device->id(), entry.icon);
    if (iconPath.isEmpty())
        iconPath = Defs::safeIconFile(device->id(), entry.pkgId);
    if (iconPath.isEmpty())
        iconPath = QStringLiteral(":/imgs/tray/tray_dark");
    // The banner is posted by a notifier app wearing the icon and name of the phone app.
    MacNotifications::Origin origin;
    origin.deviceId = device->id();
    origin.pkgId = entry.pkgId;
    origin.label = appLabel.isEmpty() ? title : appLabel;
    origin.iconFile = Defs::safeIconFile(device->id(), entry.pkgId);
    if (origin.iconFile.isEmpty())
        origin.iconFile = Defs::safeIconFile(device->id(), entry.icon);
    QList<MacNotifications::Action> actions;
    if (entry.otp.confidence != OtpConfidence::Low && !entry.otp.code.isEmpty())
        actions.append({NotificationHelper::kOtpCopyActionIndex, tr("Copy", "otp.copy"), false});
    for (const NotificationHelper::Action &a : entry.actions)
        actions.append({a.index, a.title, a.hasReply});
    macNotifications->post(entry.identity, title, subtitle, entry.msg,
                           device->id() + QLatin1Char('/') + entry.pkgId,
                           entry.postTime, iconPath, actions, entry.silent, origin);
}

QString MainWindow::deviceDisplayName(const QString &deviceId) const
{
    Device *dev = devicesManager != nullptr ? devicesManager->get(deviceId) : nullptr;
    const QString model = dev != nullptr ? dev->model() : profiles->modelHint(deviceId);
    return profiles->displayName(deviceId, model.isEmpty() ? deviceId : model);
}

brand_catalog::Brand MainWindow::deviceBrand(const QString &deviceId) const
{
    Device *dev = devicesManager != nullptr ? devicesManager->get(deviceId) : nullptr;
    if (dev != nullptr)
        return brand_catalog::identify(dev->manufacturer(), dev->brand(), dev->model(), dev->marketName());
    const QString hint = profiles != nullptr ? profiles->modelHint(deviceId) : QString();
    return brand_catalog::identify(QString(), QString(), hint, QString());
}

void MainWindow::requestBrand(const QString &deviceId) const
{
    if (brandLogos == nullptr)
        return;
    const brand_catalog::Brand brand = deviceBrand(deviceId);
    if (brand.isValid())
        const_cast<BrandLogos *>(brandLogos)->ensure(brand.id, brand.domain);
}

QImage MainWindow::wallpaperImage(const QString &deviceId) const
{
    if (deviceId.isEmpty())
        return QImage();
    const QString path = Defs::localWallpaperPath(deviceId);
    if (!QFileInfo::exists(path))
        return QImage();
    QImage image(path);
    return image;
}

QPixmap MainWindow::deviceIcon(const QString &deviceId, int size, qreal dpr) const
{
    if (profiles == nullptr || size <= 0)
        return QPixmap();
    requestBrand(deviceId);
    const QString custom = profiles->iconPath(deviceId);
    // A user-chosen image always wins over the generated brand + wallpaper icon.
    if (!custom.isEmpty() && DeviceProfiles::presetOf(custom).isEmpty())
        return profiles->icon(deviceId, size, dpr, palette());
    const QImage wallpaper = wallpaperImage(deviceId);
    const brand_catalog::Brand brand = deviceBrand(deviceId);
    const qreal scale = dpr > 0 ? dpr : 1.0;
    const int px = qRound(size * scale);
    const QPixmap logo = brandLogos != nullptr && brand.isValid()
                             ? brandLogos->pixmap(brand.id, qRound(px * 0.52), 1.0)
                             : QPixmap();
    if (wallpaper.isNull() && logo.isNull())
        return profiles->icon(deviceId, size, dpr, palette());

    QPixmap out(px, px);
    out.fill(Qt::transparent);
    QPainter painter(&out);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(0, 0, px, px), px * 0.22, px * 0.22);
    painter.setClipPath(clip);
    if (!wallpaper.isNull()) {
        QImage square = wallpaper.scaled(px, px, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        const int x = (square.width() - px) / 2;
        const int y = (square.height() - px) / 2;
        painter.drawImage(QRect(0, 0, px, px), square.copy(x, y, px, px));
        painter.fillRect(0, 0, px, px, QColor(0, 0, 0, 36));
    } else {
        painter.fillPath(clip, palette().color(QPalette::Highlight));
    }
    if (!logo.isNull()) {
        const qreal badge = px * 0.68;
        const QRectF badgeRect((px - badge) / 2.0, (px - badge) / 2.0, badge, badge);
        painter.setClipping(false);
        painter.setPen(Qt::NoPen);
        // A light logo (white brand marks) would vanish on a white disc: pick a dark disc for it, by the
        // alpha-weighted mean luminance of the logo, and add a thin rim so the disc reads on any wallpaper.
        const QImage logoImage = logo.toImage().convertToFormat(QImage::Format_ARGB32);
        qreal weight = 0.0;
        qreal luminance = 0.0;
        for (int y = 0; y < logoImage.height(); ++y) {
            const QRgb *row = reinterpret_cast<const QRgb *>(logoImage.constScanLine(y));
            for (int x = 0; x < logoImage.width(); ++x) {
                const qreal a = qAlpha(row[x]) / 255.0;
                weight += a;
                luminance += a * (0.2126 * qRed(row[x]) + 0.7152 * qGreen(row[x]) + 0.0722 * qBlue(row[x])) / 255.0;
            }
        }
        const bool lightLogo = weight > 0.0 && luminance / weight > 0.7;
        painter.setBrush(lightLogo ? QColor(28, 30, 36, 235) : QColor(255, 255, 255, 225));
        painter.setPen(QPen(lightLogo ? QColor(255, 255, 255, 90) : QColor(0, 0, 0, 40), qMax<qreal>(1.0, px * 0.012)));
        painter.drawEllipse(badgeRect);
        painter.setPen(Qt::NoPen);
        // Keep the logo's proportions: fit it inside the square slot instead of stretching it.
        const qreal slot = px * 0.52;
        const QSizeF fitted = QSizeF(logo.size()).scaled(slot, slot, Qt::KeepAspectRatio);
        const QRectF logoRect((px - fitted.width()) / 2.0, (px - fitted.height()) / 2.0, fitted.width(), fitted.height());
        painter.drawPixmap(logoRect, logo, QRectF(logo.rect()));
    }
    painter.end();
    out.setDevicePixelRatio(scale);
    return out;
}

DeviceInfoSnapshot MainWindow::deviceSnapshot(const QString &deviceId) const
{
    DeviceInfoSnapshot s;
    s.id = deviceId;
    Device *dev = devicesManager != nullptr ? devicesManager->get(deviceId) : nullptr;
    s.modelHint = dev != nullptr ? dev->model() : profiles->modelHint(deviceId);
    const bool online = dev != nullptr && dev->online();
    s.connected = online;
    // Without adb (paired over Wi-Fi, or kept by the Wi-Fi link) the phone is on the network.
    const QString transport = online ? transportOfDevice(dev) : profiles->lastConnection(deviceId);
    s.transport = transport == QLatin1String("tcp") ? DeviceInfoSnapshot::Transport::Tcp
                  : transport == QLatin1String("link") ? DeviceInfoSnapshot::Transport::Link
                  : transport == QLatin1String("usb") ? DeviceInfoSnapshot::Transport::Usb
                                                       : DeviceInfoSnapshot::Transport::None;
    if (dev != nullptr) {
        const Device::PairingState state = dev->pairingState();
        s.paired = state == Device::PairingState::Paired;
        s.pairingPending = state == Device::PairingState::Pending;
        s.legacyApp = state == Device::PairingState::Legacy;
        // No explicit "installed" flag exists: any sign of the phone app counts.
        s.companionInstalled = online && (state != Device::PairingState::Unpaired || helloSeen.contains(deviceId));
        if (online)
            s.lastSeen = QDateTime::currentDateTime();
    }
    const bool supported = nativeLaunchers && nativeLaunchers->isSupported();
    s.launchersSupported = supported;
    s.hasHomeLauncher = supported && nativeLaunchers->hasHomeLauncher(deviceId);
    return s;
}

QList<DeviceInfoSnapshot> MainWindow::allSnapshots() const
{
    QStringList ids = profiles->knownDeviceIds();
    if (devicesManager != nullptr) {
        const QList<Device *> live = devicesManager->allDevices();
        for (Device *dev : live) {
            if (!ids.contains(dev->id()))
                ids.append(dev->id());
        }
    }
    QList<DeviceInfoSnapshot> list;
    for (const QString &id : qAsConst(ids))
        list.append(deviceSnapshot(id));
    return list;
}

void MainWindow::refreshCenterDevice(const QString &deviceId)
{
    if (deviceCenter && !deviceId.isEmpty())
        deviceCenter->updateDevice(deviceSnapshot(deviceId));
    refreshMainCenterCard(deviceId);
    if (!deviceId.isEmpty() && deviceId == boundDeviceId)
        refreshDeviceView();
}

void MainWindow::refreshCenterAll()
{
    if (deviceCenter)
        deviceCenter->setDevices(allSnapshots());
    rebuildDeviceList();
    refreshDeviceView();
}

void MainWindow::refreshDeviceNames()
{
    for (int i = 0; i < ui->devices->count(); ++i)
        ui->devices->setItemText(i, deviceDisplayName(ui->devices->itemData(i).toString()));
    if (devicesManager != nullptr) {
        const QList<Device *> live = devicesManager->allDevices();
        for (Device *dev : live)
            updateTrayStatus(dev);
    }
    refreshCallPopupNames();
    updateWindowTitle();
}

void MainWindow::onProfileChanged(const QString &deviceId)
{
    refreshDeviceNames();
    refreshCenterDevice(deviceId);
    refreshLaunchpadIdentity(deviceId);
    if (!nativeLaunchers || !nativeLaunchers->isSupported())
        return;
    const QString name = deviceDisplayName(deviceId);
    nativeLaunchers->setDeviceName(deviceId, name);
    if (nativeNames.value(deviceId) != name) {
        nativeNames.insert(deviceId, name);
        nativeLaunchers->renameDevice(deviceId, name);
    }
    applyFolderIcons(deviceId);
    // The Home launcher carries the name and the icon of the device: write it again.
    if (nativeLaunchers->hasHomeLauncher(deviceId))
        nativeLaunchers->createHomeLauncher(deviceId, name, homeIconFile(deviceId));
}

void MainWindow::prepareNativeNames(const QString &deviceId)
{
    if (!nativeLaunchers || deviceId.isEmpty())
        return;
    const QString name = deviceDisplayName(deviceId);
    nativeLaunchers->setDeviceName(deviceId, name);
    nativeNames.insert(deviceId, name);
    if (!migratedDevices.contains(deviceId)) {
        migratedDevices.insert(deviceId);
        nativeLaunchers->migrateLegacyLaunchers(deviceId, name);
    }
}

QString MainWindow::homeIconFile(const QString &deviceId) const
{
    const QString dir = appDataDir() + QStringLiteral("/device_icons");
    if (!QDir().mkpath(dir))
        return QString();

    // The native Home launcher uses the same composed icon as the card, view and Launchpad:
    // custom image first, otherwise wallpaper + brand, otherwise the device preset.
    const QPixmap icon = deviceIcon(deviceId, 256, 1.0);
    if (icon.isNull())
        return QString();

    const QString hash = QString::fromLatin1(
        QCryptographicHash::hash(deviceId.toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
    const QString path = dir + QStringLiteral("/home_") + hash + QStringLiteral(".png");
    QImage image = icon.toImage().convertToFormat(QImage::Format_ARGB32);
    image = NativeLauncherWriter::squaredIcon(image);
    if (image.isNull() || !image.save(path, "PNG"))
        return QString();
    return path;
}

void MainWindow::applyFolderIcons(const QString &deviceId)
{
    if (!nativeLaunchers || !nativeLaunchers->isSupported() || deviceId.isEmpty())
        return;
    nativeLaunchers->updateFolderIcons(deviceId, deviceIcon(deviceId, 512, 1.0).toImage());
}

void MainWindow::addHomeLauncher(const QString &deviceId)
{
    if (!nativeLaunchers || !nativeLaunchers->isSupported())
        return;
    prepareNativeNames(deviceId);
    const QString name = deviceDisplayName(deviceId);
    const NativeLauncherResult r = nativeLaunchers->createHomeLauncher(deviceId, name, homeIconFile(deviceId));
    if (r.succeeded > 0) {
        applyFolderIcons(deviceId);
        showTrayInfo(tr("Home launcher created for %1.", "home.msg.launcher_created").arg(name));
        showHomeLauncherCreated(deviceId, name);
    } else {
        const QString text = tr("Could not create the Home launcher for %1.", "home.msg.launcher_failed").arg(name);
        showTrayInfo(text + (r.errorText.isEmpty() ? QString() : " " + r.errorText), true);
        auto *box = new QMessageBox(QMessageBox::Warning, tr("Launcher not created", "home.err.title"), text,
                                    QMessageBox::Ok, this);
        box->setTextFormat(Qt::PlainText);
        box->setInformativeText(tr("Check that FUP can write to the launchers folder and try again.", "home.err.body"));
        if (!r.errorText.isEmpty())
            box->setDetailedText(r.errorText);
        box->setAttribute(Qt::WA_DeleteOnClose);
        native_dialogs::open(box);
    }
    refreshHomeLauncherUi(deviceId);
}

void MainWindow::toggleHomeLauncher(const QString &deviceId)
{
    if (deviceId.isEmpty())
        return;
    if (!nativeLaunchers || !nativeLaunchers->isSupported()) {
        showTrayInfo(tr("Desktop launchers are not available on this system.", "home.msg.launcher_unsupported"), true);
        return;
    }
    if (nativeLaunchers->hasHomeLauncher(deviceId))
        removeHomeLauncher(deviceId);
    else
        addHomeLauncher(deviceId);
}

QString MainWindow::homeLauncherLocation(const QString &deviceId) const
{
#ifdef Q_OS_MACOS
    // ~/Applications/Apps de FUP/<device>/<launcher>.app, found by the marker the writer leaves
    // in each bundle ("fup-launcher-v1", device id, "@home").
    const QDir root(QDir::homePath() + QStringLiteral("/Applications/Apps de FUP"));
    const QStringList folders = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const QString &folder : folders) {
        const QDir dir(root.filePath(folder));
        const QStringList bundles = dir.entryList(QStringList(QStringLiteral("*.app")), QDir::Dirs | QDir::NoSymLinks);
        for (const QString &bundle : bundles) {
            QFile marker(dir.filePath(bundle) + QStringLiteral("/Contents/Resources/fup_launcher.txt"));
            if (!marker.open(QIODevice::ReadOnly))
                continue;
            const QList<QByteArray> lines = marker.read(4096).split('\n');
            if (lines.size() >= 3 && lines.at(0) == "fup-launcher-v1" && QString::fromUtf8(lines.at(1)) == deviceId
                && QString::fromUtf8(lines.at(2)) == NativeLauncherWriter::homeMarkerPkg())
                return dir.filePath(bundle);
        }
    }
    return QString();
#elif defined(Q_OS_WIN)
    Q_UNUSED(deviceId)
    const QStringList programs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    return programs.isEmpty() ? QString() : programs.first() + QStringLiteral("/FUP");
#else
    Q_UNUSED(deviceId)
    return QDir::homePath() + QStringLiteral("/.local/share/applications");
#endif
}

void MainWindow::revealInFileManager(const QString &path)
{
    if (path.isEmpty())
        return;
#ifdef Q_OS_MACOS
    // A bundle is selected in its folder; anything else is opened.
    if (path.endsWith(QStringLiteral(".app")) && QProcess::startDetached(QStringLiteral("/usr/bin/open"),
                                                                       {QStringLiteral("-R"), path}))
        return;
#endif
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void MainWindow::showHomeLauncherCreated(const QString &deviceId, const QString &name)
{
    const QString location = homeLauncherLocation(deviceId);
    auto *box = new QMessageBox(QMessageBox::Information, tr("Launcher created", "home.created.title"),
                                tr("Home launcher created for %1.", "home.msg.launcher_created").arg(name),
                                QMessageBox::NoButton, this);
    box->setTextFormat(Qt::PlainText);
    QString where = tr("Opening it shows the Home of this phone, without the control center.", "home.created.body");
    if (!location.isEmpty())
        where += QStringLiteral("\n\n") + tr("Location: %1", "home.created.where").arg(QDir::toNativeSeparators(location));
    box->setInformativeText(where);
    QPushButton *show = nullptr;
    if (!location.isEmpty()) {
#if defined(Q_OS_MACOS)
        show = box->addButton(tr("Show in Finder", "home.created.show_mac"), QMessageBox::ActionRole);
#elif defined(Q_OS_WIN)
        show = box->addButton(tr("Show in File Explorer", "home.created.show_win"), QMessageBox::ActionRole);
#else
        show = box->addButton(tr("Show in file manager", "home.created.show_linux"), QMessageBox::ActionRole);
#endif
    }
    QPushButton *pin = nullptr;
#ifdef Q_OS_MACOS
    // Never automatic: this button only opens a second question.
    if (!location.isEmpty() && location.endsWith(QStringLiteral(".app")))
        pin = box->addButton(tr("Pin to Dock...", "home.created.pin"), QMessageBox::ActionRole);
#endif
    QPushButton *close = box->addButton(tr("Close", "home.created.close"), QMessageBox::RejectRole);
    box->setDefaultButton(close);
    box->setEscapeButton(close);
    box->setAttribute(Qt::WA_DeleteOnClose);
    connect(box, &QMessageBox::buttonClicked, this, [this, box, show, pin, location, name](QAbstractButton *b) {
        if (show != nullptr && b == show)
            revealInFileManager(location);
        else if (pin != nullptr && b == pin)
            confirmPinToDock(location, name);
        Q_UNUSED(box)
    });
    native_dialogs::open(box);
}

void MainWindow::confirmPinToDock(const QString &bundlePath, const QString &name)
{
    auto *box = new QMessageBox(QMessageBox::Question, tr("Pin to Dock?", "home.dock.title"),
                                tr("Add the launcher of %1 to the Dock?", "home.dock.text").arg(name),
                                QMessageBox::NoButton, this);
    box->setTextFormat(Qt::PlainText);
    box->setInformativeText(tr("The Dock restarts for a moment to show it. You can remove it later by dragging it out of the Dock.",
                               "home.dock.body"));
    QPushButton *pin = box->addButton(tr("Pin to Dock", "home.dock.ok"), QMessageBox::AcceptRole);
    QPushButton *cancel = box->addButton(tr("Cancel", "home.dock.cancel"), QMessageBox::RejectRole);
    box->setDefaultButton(cancel);
    box->setEscapeButton(cancel);
    box->setAttribute(Qt::WA_DeleteOnClose);
    connect(box, &QMessageBox::buttonClicked, this, [this, pin, bundlePath](QAbstractButton *b) {
        if (b != pin)
            return;
        QString error;
        if (dock_pin::pin(bundlePath, &error))
            showTrayInfo(tr("Launcher pinned to the Dock.", "home.dock.done"));
        else
            showTrayInfo(tr("Could not pin the launcher to the Dock.", "home.dock.failed")
                         + (error.isEmpty() ? QString() : QStringLiteral(" ") + error), true);
    });
    native_dialogs::open(box);
}

void MainWindow::refreshHomeLauncherUi(const QString &deviceId)
{
    refreshCenterDevice(deviceId);
    refreshLaunchpadIdentity(deviceId);
    if (actionHomeLauncher != nullptr) {
        const QString id = boundDeviceId.isEmpty() ? currentDeviceId : boundDeviceId;
        const bool supported = nativeLaunchers && nativeLaunchers->isSupported();
        const bool has = supported && !id.isEmpty() && nativeLaunchers->hasHomeLauncher(id);
        actionHomeLauncher->setVisible(supported);
        actionHomeLauncher->setEnabled(!id.isEmpty());
        actionHomeLauncher->setText(has ? tr("Remove Home launcher", "cc.act.remove_home")
                                        : tr("Add Home launcher", "cc.act.add_home"));
    }
}

void MainWindow::removeHomeLauncher(const QString &deviceId)
{
    if (!nativeLaunchers || !nativeLaunchers->isSupported())
        return;
    const NativeLauncherResult r = nativeLaunchers->removeHomeLauncher(deviceId);
    if (r.failed > 0)
        showTrayInfo(tr("Could not remove the Home launcher.", "home.msg.launcher_remove_failed"), true);
    else
        showTrayInfo(tr("Home launcher removed.", "home.msg.launcher_removed"));
    refreshHomeLauncherUi(deviceId);
}

void MainWindow::reconnectDevice(const QString &deviceId)
{
    Device *dev = devicesManager->get(deviceId);
    if (dev != nullptr) {
        dev->connectDevice();
        if (dev->isRemote())
            tryAdbWifi(deviceId, true);  // no adb: also try adb over Wi-Fi right now
    } else {
        loadDevices();  // not listed by adb now: look for it again
    }
}

void MainWindow::openAdbWifiLinker(const QString &deviceId)
{
    Device *dev = devicesManager != nullptr ? devicesManager->get(deviceId) : nullptr;
    if (dev == nullptr)
        return;
    AdbWifiDialog dialog(config.adbPath(), dev->peerAddress(), deviceDisplayName(deviceId), this,
                         config.deviceSetting(deviceId, QStringLiteral("lastAdbWifiPort"), 0).toInt());
    dialog.exec();
    rememberAdbWifiPort(deviceId, dialog.connectedTarget());
    // A connection made in the dialog shows up on the next adb poll; look sooner than that.
    loadDevices();
}

void MainWindow::tryAdbWifi(const QString &deviceId, bool force)
{
    Device *dev = devicesManager != nullptr ? devicesManager->get(deviceId) : nullptr;
    if (dev == nullptr || !dev->isRemote() || !dev->online() || !AdbWifiConnector::validHost(dev->peerAddress())) {
        if (dev != nullptr && force)
            qInfo() << "adb wifi: skipped" << deviceId << "remote" << dev->isRemote() << "online" << dev->online()
                    << "peer" << dev->peerAddress();
        return;
    }
    if (!force && !config.deviceSetting(deviceId, QStringLiteral("autoAdbWifi"), true).toBool())
        return;
    const QString adbBinary = config.adbPath();
    if (adbBinary.isEmpty())
        return;
    AutoAdb &state = autoAdb[deviceId];
    if (!state.run.isNull() && state.run->running())
        return;
    const QDateTime now = QDateTime::currentDateTime();
    if (!force && state.next.isValid() && now < state.next)
        return;
    // A new connector per attempt: the phone may have another address by now.
    if (!state.run.isNull())
        state.run->deleteLater();
    state.run = new AdbWifiConnector(adbBinary, dev->peerAddress(), this);
    state.run->setPreferredPort(config.deviceSetting(deviceId, QStringLiteral("lastAdbWifiPort"), 0).toInt());
    qInfo() << "adb wifi: trying" << deviceId << dev->peerAddress();
    connect(state.run, &AdbWifiConnector::finished, this, [this, deviceId](bool ok, const QString &target) {
        qInfo() << "adb wifi: result" << deviceId << ok << target;
        AutoAdb &st = autoAdb[deviceId];
        rememberAdbWifiPort(deviceId, target);
        // Retries back off (30 s, 2 min, 10 min, then every 10 min) so the network is not flooded.
        static const int delays[] = {30, 120, 600};
        st.failures = ok ? 0 : st.failures + 1;
        st.next = QDateTime::currentDateTime().addSecs(delays[qMin(st.failures, 2)]);
        if (ok)
            loadDevices();  // adb now lists the phone: merge it without waiting for the next poll
    });
    state.run->start();
}

void MainWindow::rememberAdbWifiPort(const QString &deviceId, const QString &target)
{
    bool ok = false;
    const int port = target.section(QLatin1Char(':'), 1, 1).toInt(&ok);
    if (ok && port > 0 && port < 65536)
        config.setDeviceSetting(deviceId, QStringLiteral("lastAdbWifiPort"), port);
}

void MainWindow::autoAdbWifiTick()
{
    if (devicesManager == nullptr)
        return;
    const QList<Device *> live = devicesManager->allDevices();
    for (Device *dev : live)
        tryAdbWifi(dev->id(), false);
}

void MainWindow::forgetDevice(const QString &deviceId)
{
    if (deviceId.isEmpty())
        return;
    Device *dev = devicesManager->get(deviceId);
    if (nativeLaunchers && nativeLaunchers->isSupported()) {
        nativeLaunchers->removeLaunchers(deviceId);
        nativeLaunchers->removeHomeLauncher(deviceId);
    }
    if (dev != nullptr)
        dev->unpair();  // tells the phone to drop its token too
    config.resetPairing(deviceId);
    // Paired over Wi-Fi (or kept by the Wi-Fi link): it must leave the saved lists too.
    devicesManager->forgetRemote(deviceId);
    if (Defs::isValidRemoteId(deviceId)) {
        devicesManager->deviceRemovedSlot(deviceId);
        removeDevice(deviceId);
    }
    config.clearDeviceSettings(deviceId);
    // Cached icons of this device only (same guard as "Clear cache").
    const QString iconsDir = QDir::cleanPath(Defs::localIconsPath(deviceId));
    const QString root = QDir::cleanPath(Defs::localPath(QString()));
    if (iconsDir.startsWith(root + "/") && iconsDir.endsWith("/icons"))
        QDir(iconsDir).removeRecursively();
    const QString wallpaperPath = QDir::cleanPath(Defs::localWallpaperPath(deviceId));
    if (wallpaperPath.startsWith(root + "/"))
        QFile::remove(wallpaperPath);
    if (QPointer<LaunchpadWindow> home = launchpads.take(deviceId)) {
        home->hide();
        home->deleteLater();
    }
    nativeNames.remove(deviceId);
    migratedDevices.remove(deviceId);
    helloSeen.remove(deviceId);
    if (QPointer<AdbWifiConnector> run = autoAdb.take(deviceId).run)
        run->deleteLater();
    profiles->forget(deviceId);
    // A phone that is connected right now stays in the list as a new device.
    if (dev != nullptr)
        profiles->noteSeen(deviceId, dev->model(), transportOfDevice(dev));
    refreshLauncherMarks();
    refreshCenterAll();
    refreshDeviceNames();
}

void MainWindow::ensureDeviceCenter()
{
    if (deviceCenter)
        return;
    auto *center = new DeviceCenter(profiles, &config, nullptr);
    center->setAttribute(Qt::WA_QuitOnClose, false);
    deviceCenter = center;
    connect(center, &DeviceCenter::reconnectRequested, this, &MainWindow::reconnectDevice);
    connect(center, &DeviceCenter::adbWifiRequested, this, &MainWindow::openAdbWifiLinker);
    connect(center, &DeviceCenter::pairRequested, this, [this](const QString &id) {
        if (Device *dev = devicesManager->get(id))
            dev->pairFromUser();
        else
            showTrayInfo(tr("Connect the device to use this", "cc.tip.offline"));
    });
    connect(center, &DeviceCenter::unpairRequested, this, [this](const QString &id) {
        if (Device *dev = devicesManager->get(id))
            dev->unpair();
        else
            showTrayInfo(tr("Connect the device to use this", "cc.tip.offline"));
    });
    connect(center, &DeviceCenter::openHomeRequested, this, &MainWindow::openHome);
    connect(center, &DeviceCenter::addHomeLauncherRequested, this, &MainWindow::addHomeLauncher);
    connect(center, &DeviceCenter::removeHomeLauncherRequested, this, &MainWindow::removeHomeLauncher);
    connect(center, &DeviceCenter::configureHomeRequested, this, &MainWindow::configureHome);
    connect(center, &DeviceCenter::homeSettingsApplied, this, [this](const QString &deviceId) {
        if (LaunchpadWindow *home = launchpads.value(deviceId).data())
            home->reloadSettings();
    });
    connect(center, &DeviceCenter::addAllLaunchersRequested, this, &MainWindow::createLaunchersFor);
    connect(center, &DeviceCenter::removeAllLaunchersRequested, this, &MainWindow::removeLaunchersFor);
    connect(center, &DeviceCenter::forgetRequested, this, &MainWindow::forgetDevice);
    connect(center, &DeviceCenter::setupRequested, this, &MainWindow::openSetupPhone);
    center->setDevices(allSnapshots());
}

void MainWindow::showControlCenter()
{
    // A dialog that is open (and may be hidden behind other windows) comes first: the rest of FUP is
    // blocked until it is answered.
    if (ModalGuard::raiseModal())
        return;
    if (isMinimized())
        setWindowState(windowState() & ~Qt::WindowMinimized);

    // Opening FUP restores adb reverse, relaunches the companion helper and requests a fresh
    // launcher list. It does not restart logcat or scrcpy processes already owned by the device.
    if (devicesManager != nullptr) {
        for (Device *dev : devicesManager->allDevices()) {
            if (dev != nullptr && !dev->nulled())
                dev->resumeHelper();
        }
    }

    showListPage();
    // Regular app first: an accessory (Dock-less) app shows its windows over whatever Space is active,
    // even the full-screen one of another app. As a regular app macOS takes the user to its desktop.
    mac_effects::setDockVisible(true);
    mac_effects::keepOnDesktop(this);
    show();
    mac_effects::moveToDesktopIfFullScreen(this);
    raise();
    activateWindow();
    // Activate once the window exists: macOS then switches to the Space the window lives on.
    mac_effects::activateApplication();
}

void MainWindow::openControlCenter()
{
    showControlCenter();
}

void MainWindow::openDeviceSettings(const QString &deviceId)
{
    const QString id = deviceId.isEmpty() ? currentDeviceId : deviceId;
    if (id.isEmpty() || devicePanel == nullptr)
        return;

    // Only bring the window up when it is not already in front (Launchpad, tray): showControlCenter
    // also moves it to the active desktop, which sent it to another monitor from its own toolbar.
    if (!(isVisible() && !isMinimized() && isActiveWindow()))
        showControlCenter();
    if (boundDeviceId != id)
        enterDevice(id);

    const DeviceInfoSnapshot snapshot = deviceSnapshot(id);
    devicePanel->setDevice(id, snapshot.connected);
    devicePanel->setCurrentIndex(0);

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Settings for %1", "cc.dialog.title").arg(deviceDisplayName(id)));
    dialog.resize(760, 560);
    auto *layout = new QVBoxLayout(&dialog);
    devicePanel->setParent(&dialog);
    layout->addWidget(devicePanel, 1);
    devicePanel->show();
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    buttons->button(QDialogButtonBox::Close)->setText(tr("Close", "cc.dialog.close"));
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);

    dialog.exec();
    devicePanel->hide();
    devicePanel->setParent(this);
}

void MainWindow::configureHome(const QString &deviceId)
{
    if (deviceId.isEmpty())
        return;
    LaunchpadSettingsDialog dialog(deviceId, deviceCenter ? static_cast<QWidget *>(deviceCenter.data())
                                                          : static_cast<QWidget *>(this));
    connect(&dialog, &LaunchpadSettingsDialog::settingsApplied, this, [this](const QString &id) {
        if (LaunchpadWindow *home = launchpads.value(id).data())
            home->reloadSettings();
    });
    const auto pushLauncherState = [this, &dialog](const QString &id) {
        const bool ok = nativeLaunchers && nativeLaunchers->isSupported();
        dialog.setHomeLauncherState(ok, ok && nativeLaunchers->hasHomeLauncher(id));
    };
    pushLauncherState(deviceId);
    connect(&dialog, &LaunchpadSettingsDialog::homeLauncherRequested, this,
            [this, pushLauncherState](const QString &id) {
                toggleHomeLauncher(id);
                pushLauncherState(id);
            });
    dialog.exec();
}

LaunchpadWindow *MainWindow::ensureLaunchpad(const QString &deviceId)
{
    if (LaunchpadWindow *existing = launchpads.value(deviceId).data())
        return existing;
    const QIcon icon(deviceIcon(deviceId, 64, devicePixelRatioF()));
    auto *home = new LaunchpadWindow(deviceId, deviceDisplayName(deviceId), icon, nullptr);
    home->setAttribute(Qt::WA_QuitOnClose, false);
    home->setIconsDirectory(Defs::localIconsPath(deviceId));
    home->setHandleSettingsInternally(false);
    home->setLauncherActionsEnabled(nativeLaunchers && nativeLaunchers->isSupported());
    launchpads.insert(deviceId, home);
    connect(home, &LaunchpadWindow::appActivated, this,
            [this](const QString &id, const QString &pkgId, const QString &) { launchFromHome(id, pkgId); });
    connect(home, &LaunchpadWindow::appContextAction, this,
            [this](const QString &id, const QString &pkgId, const QString &action) {
                if (action == QLatin1String("add_launcher"))
                    addAppLauncher(id, pkgId);
                else
                    phoneAppAction(id, pkgId, action);   // force_stop, clear_cache, clear_data, uninstall
                // "copy_link" is handled by the Home window itself.
            });
    connect(home, &LaunchpadWindow::settingsRequested, this, &MainWindow::openDeviceSettings);
    connect(home, &LaunchpadWindow::homeLauncherRequested, this, &MainWindow::toggleHomeLauncher);
    connect(home, &LaunchpadWindow::reconnectRequested, this, &MainWindow::reconnectDevice);
    connect(home, &LaunchpadWindow::refreshRequested, this, [this](const QString &id) {
        if (Device *dev = devicesManager->get(id))
            dev->requestAction(Defs::KEY_GET_LAUNCHERS);
    });
    fillLaunchpad(deviceId);
    return home;
}

void MainWindow::fillLaunchpad(const QString &deviceId)
{
    LaunchpadWindow *home = launchpads.value(deviceId).data();
    if (home == nullptr)
        return;
    QList<LaunchpadApp> apps;
    Device *dev = devicesManager->get(deviceId);
    if (dev != nullptr) {
        foreach (LauncherInfo *info, dev->launchers()) {
            LaunchpadApp app;
            app.pkgId = info->pkgId;
            app.activity = info->activityId;
            app.label = info->label;
            apps.append(app);
        }
    }
    home->setApps(apps);
    refreshLaunchpadIdentity(deviceId);
}

void MainWindow::refreshLaunchpadIdentity(const QString &deviceId)
{
    LaunchpadWindow *home = launchpads.value(deviceId).data();
    Device *dev = devicesManager != nullptr ? devicesManager->get(deviceId) : nullptr;
    const bool launchersOk = nativeLaunchers && nativeLaunchers->isSupported();

    if (home != nullptr) {
        home->setDeviceName(deviceDisplayName(deviceId));
        home->setDeviceIcon(QIcon(deviceIcon(deviceId, 64, devicePixelRatioF())));
        home->setDeviceOnline(dev != nullptr && dev->online());
        home->setLauncherActionsEnabled(launchersOk);
        home->setHomeLauncherState(launchersOk, launchersOk && nativeLaunchers->hasHomeLauncher(deviceId));
    }

    // Refresh an existing Home launcher when the composed device icon changes (wallpaper, brand,
    // custom image or identity). Do not create a launcher implicitly.
    if (launchersOk && nativeLaunchers->hasHomeLauncher(deviceId)) {
        prepareNativeNames(deviceId);
        nativeLaunchers->createHomeLauncher(deviceId, deviceDisplayName(deviceId), homeIconFile(deviceId));
    }
}

void MainWindow::launchFromHome(const QString &deviceId, const QString &pkgId)
{
    if (!tryLaunch(deviceId, pkgId)) {
        if (LaunchpadWindow *home = launchpads.value(deviceId).data())
            home->showFooterMessage(tr("The app is not available now. Check the phone connection.",
                                       "home.msg.launch_failed"));
    }
}

void MainWindow::openHome(const QString &deviceId)
{
    QString id = deviceId;
    if (id.isEmpty())
        id = currentDeviceId;
    if (id.isEmpty() && !profiles->knownDeviceIds().isEmpty())
        id = profiles->knownDeviceIds().first();
    if (id.isEmpty()) {
        showTrayInfo(tr("Connect the device to use this", "cc.tip.offline"));
        return;
    }
    // The id may come from a fup://home link: only phones FUP knows are accepted.
    if (devicesManager->get(id) == nullptr && !profiles->knownDeviceIds().contains(id)) {
        qWarning() << "ignoring fup:// home request for an unknown device";
        return;
    }
    LaunchpadWindow *home = ensureLaunchpad(id);
    fillLaunchpad(id);
    home->showLaunchpad();
}

void MainWindow::openToolsCheck()
{
    OnboardingDialog::runToolsCheck(this);
}

void MainWindow::openUpdatesCheck()
{
    checkAppForUpdates();
    QTimer::singleShot(0, &ToolsManager::instance(), []() {
        ToolsManager::instance().checkForUpdates();
    });
    OnboardingDialog::runToolsCheck(this);
}

void MainWindow::checkAppForUpdates(bool silent)
{
    if (appUpdateCheckRunning)
        return;

    if (appUpdateNetwork == nullptr)
        appUpdateNetwork = new QNetworkAccessManager(this);

    appUpdateCheckRunning = true;
    QNetworkRequest request(QUrl(QStringLiteral(
        "https://api.github.com/repos/rsanjuan87/FUP/releases/latest")));
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setRawHeader("User-Agent", "FUP");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(15000);

    QNetworkReply *reply = appUpdateNetwork->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, silent]() {
        const bool networkOk = reply->error() == QNetworkReply::NoError;
        const QByteArray body = reply->readAll();
        reply->deleteLater();
        appUpdateCheckRunning = false;

        if (!networkOk) {
            showAppUpdateCheckResult(false, QString(), QString(), silent);
            return;
        }

        QJsonParseError parseError;
        const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
            showAppUpdateCheckResult(false, QString(), QString(), silent);
            return;
        }

        const QJsonObject release = document.object();
        const QString version = release.value(QStringLiteral("tag_name")).toString().trimmed();
        QUrl releaseUrl(release.value(QStringLiteral("html_url")).toString());
        if (version.isEmpty()) {
            showAppUpdateCheckResult(false, QString(), QString(), silent);
            return;
        }
        if (releaseUrl.scheme() != QLatin1String("https")
                || releaseUrl.host() != QLatin1String("github.com")) {
            releaseUrl = QUrl(QStringLiteral("https://github.com/rsanjuan87/FUP/releases/latest"));
        }
        config.setUiSetting("updates/appLastCheck", QDateTime::currentSecsSinceEpoch());
        showAppUpdateCheckResult(true, version, releaseUrl.toString(), silent);
    });
}

void MainWindow::showAppUpdateCheckResult(bool ok, const QString &latestVersion,
                                          const QString &releaseUrl, bool silent)
{
    if (tray == nullptr)
        return;

    if (!ok) {
        if (silent)
            return;
        tray->showMessage(tr("FUP update check", "tray.update_title"),
                          tr("Could not check for FUP updates.", "tray.update_failed"),
                          QSystemTrayIcon::Warning, 10000);
        return;
    }

    const QString currentVersion = QCoreApplication::applicationVersion();
    if (ToolsManager::compareVersions(latestVersion, currentVersion) > 0) {
        appUpdateReleaseUrl = releaseUrl;
        const QString pendingUrl = appUpdateReleaseUrl;
        QTimer::singleShot(15000, this, [this, pendingUrl]() {
            if (appUpdateReleaseUrl == pendingUrl)
                appUpdateReleaseUrl.clear();
        });
        tray->showMessage(tr("FUP update available", "tray.update_title"),
                          tr("FUP %1 is available. Click to open its release page.",
                             "tray.update_available").arg(latestVersion),
                          QSystemTrayIcon::Information, 10000);
        return;
    }

    if (silent)
        return;
    tray->showMessage(tr("FUP update check", "tray.update_title"),
                      tr("FUP is up to date (version %1).", "tray.up_to_date").arg(currentVersion),
                      QSystemTrayIcon::Information, 10000);
}

void MainWindow::openWifiPairing()
{
    WifiPairing *pairing = devicesManager->wifiPairing();
    auto *dialog = new QDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(tr("Pair a phone over Wi-Fi", "wifi.title"));
    auto *layout = new QVBoxLayout(dialog);

    auto *enable = new QCheckBox(tr("Allow phones on my Wi-Fi network", "wifi.enable"), dialog);
    enable->setChecked(devicesManager->lanEnabled());
    layout->addWidget(enable);

    auto *info = new QLabel(dialog);
    info->setTextFormat(Qt::PlainText);
    info->setWordWrap(true);
    layout->addWidget(info);

    auto *codeLabel = new QLabel(dialog);
    codeLabel->setAlignment(Qt::AlignCenter);
    QFont big = codeLabel->font();
    big.setPointSize(big.pointSize() * 3);
    big.setBold(true);
    codeLabel->setFont(big);
    codeLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(codeLabel);

    auto *secondsLabel = new QLabel(dialog);
    secondsLabel->setAlignment(Qt::AlignCenter);
    QFont small = secondsLabel->font();
    small.setPointSize(qMax(8, small.pointSize() - 2));
    secondsLabel->setFont(small);
    secondsLabel->setEnabled(false);
    layout->addWidget(secondsLabel);

    auto *qrLabel = new QLabel(dialog);
    qrLabel->setAlignment(Qt::AlignCenter);
    qrLabel->setAccessibleName(tr("Pairing QR code", "wifi.qr"));
    layout->addWidget(qrLabel);

    auto *note = new QLabel(tr("Both devices must be on the same network. Traffic on the local network "
                               "is not encrypted: use it only on a network you trust.", "wifi.note"), dialog);
    note->setWordWrap(true);
    layout->addWidget(note);

    auto *newCode = new QPushButton(tr("New code", "wifi.new_code"), dialog);
    layout->addWidget(newCode);

    auto refresh = [=]() {
        const bool on = devicesManager->lanEnabled();
        newCode->setEnabled(on);
        if (!on) {
            info->setText(tr("Turn this on to pair phones without a cable.", "wifi.off"));
            codeLabel->clear();
            secondsLabel->clear();
            qrLabel->clear();
            return;
        }
        info->setText(tr("On the phone open FUP, choose Connect over Wi-Fi and scan the QR or enter the code. "
                         "This computer: %1", "wifi.how").arg((QStringList() << WifiPairing::hostName() << WifiPairing::lanAddresses()).join(QStringLiteral(", "))));
        if (pairing->windowOpen()) {
            codeLabel->setText(pairing->code());
            secondsLabel->setText(tr("Valid for %1 s", "wifi.valid_for").arg(pairing->secondsLeft()));
            // The QR carries the same one-time code plus the addresses, so the phone needs no typing.
            const QString payload = QStringLiteral("fup://pair?h=%1&p=%2&c=%3")
                    .arg((WifiPairing::lanAddresses() << WifiPairing::hostName()).join(QLatin1Char(',')))
                    .arg(Defs::serverPort).arg(pairing->code());
            if (qrLabel->property("payload").toString() != payload) {
                qrLabel->setProperty("payload", payload);
                const qrcodegen::QrCode qr = qrcodegen::QrCode::encodeText(payload.toUtf8().constData(),
                                                                          qrcodegen::QrCode::Ecc::MEDIUM);
                const int border = 4, scale = 6, n = qr.getSize();
                QImage img((n + border * 2) * scale, (n + border * 2) * scale, QImage::Format_RGB32);
                img.fill(Qt::white);
                QPainter p(&img);
                p.setPen(Qt::NoPen);
                p.setBrush(Qt::black);
                for (int y = 0; y < n; ++y)
                    for (int x = 0; x < n; ++x)
                        if (qr.getModule(x, y))
                            p.drawRect((x + border) * scale, (y + border) * scale, scale, scale);
                p.end();
                qrLabel->setPixmap(QPixmap::fromImage(img));
            }
        } else {
            codeLabel->setText(tr("Code expired", "wifi.expired"));
            secondsLabel->clear();
            qrLabel->clear();
            qrLabel->setProperty("payload", QString());
        }
    };
    connect(enable, &QCheckBox::toggled, dialog, [=](bool on) {
        devicesManager->setLanEnabled(on);
        if (on)
            pairing->openWindow();
        refresh();
    });
    connect(newCode, &QPushButton::clicked, dialog, [=]() {
        pairing->openWindow();
        refresh();
    });
    auto *ticker = new QTimer(dialog);
    connect(ticker, &QTimer::timeout, dialog, refresh);
    ticker->start(1000);
    if (devicesManager->lanEnabled() && !pairing->windowOpen())
        pairing->openWindow();
    refresh();
    dialog->show();
}

void MainWindow::openSetupPhone()
{
    OnboardingDialog wizard(this, OnboardingDialog::PhonePageId);
    wizard.exec();
}

void MainWindow::buildActions()
{
    // macOS moves any action whose text looks like "settings" or "setup" into the application
    // menu by itself. Only the roles set explicitly (Preferences, About, Quit) should do that.
    const QList<QAction *> all = findChildren<QAction *>();
    for (QAction *action : all) {
        if (action->menuRole() == QAction::TextHeuristicRole)
            action->setMenuRole(QAction::NoRole);
    }
    ui->actionSettings->setShortcut(QKeySequence::Preferences);
#ifdef Q_OS_MACOS
    // Application menu: About, Preferences (Cmd+,) and Quit (Cmd+Q) come from the menu roles.
    ui->actionExit->setShortcut(QKeySequence::Quit);
    ui->actionExit->setMenuRole(QAction::QuitRole);
    ui->actionAbout->setMenuRole(QAction::AboutRole);
    ui->actionSettings->setMenuRole(QAction::PreferencesRole);
    // File menu: Close Window (Cmd+W) sends the window to the notification area.
    auto *closeWindowAction = new QAction(tr("Close Window", "act.close_window"), this);
    closeWindowAction->setShortcut(QKeySequence::Close);
    closeWindowAction->setMenuRole(QAction::NoRole);
    connect(closeWindowAction, &QAction::triggered, this, [this]() { close(); });
    if (!ui->menuFile->actions().isEmpty())
        ui->menuFile->insertAction(ui->menuFile->actions().constFirst(), closeWindowAction);
    else
        ui->menuFile->addAction(closeWindowAction);
    // Window menu: Minimize (Cmd+M) and Zoom; the system adds the list of open windows.
    macWindowMenu = new QMenu(tr("Window", "menu.window"), this);
    auto *minimizeAction = macWindowMenu->addAction(tr("Minimize", "act.minimize"));
    minimizeAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+M")));
    minimizeAction->setMenuRole(QAction::NoRole);
    connect(minimizeAction, &QAction::triggered, this, [this]() { showMinimized(); });
    auto *zoomAction = macWindowMenu->addAction(tr("Zoom", "act.zoom"));
    zoomAction->setMenuRole(QAction::NoRole);
    connect(zoomAction, &QAction::triggered, this, [this]() {
        setWindowState(windowState() ^ Qt::WindowMaximized);
    });
    ui->menuBar->insertMenu(ui->menuHelp->menuAction(), macWindowMenu);
    // Menus on macOS carry no icons (HIG); the toolbar uses SF Symbols instead.
    for (QAction *action : findChildren<QAction *>())
        action->setIconVisibleInMenu(false);
#endif

    actionControlCenter = new QAction(tr("Control center...", "cc.menu"), this);
    actionControlCenter->setToolTip(tr("Control center", "cc.tooltip"));
    actionControlCenter->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+D")));
    actionControlCenter->setMenuRole(QAction::NoRole);
    connect(actionControlCenter, &QAction::triggered, this, &MainWindow::openControlCenter);

    actionHome = new QAction(tr("Home", "home.header.button"), this);
    actionHome->setToolTip(tr("Open Home", "home.open.tip"));
    actionHome->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+H")));
    actionHome->setMenuRole(QAction::NoRole);
    connect(actionHome, &QAction::triggered, this, [this]() { openHome(currentDeviceId); });

    actionCheckTools = new QAction(tr("Check tools...", "tools.menu.check"), this);
    actionCheckTools->setMenuRole(QAction::NoRole);
    connect(actionCheckTools, &QAction::triggered, this, &MainWindow::openToolsCheck);
    actionSetupPhone = new QAction(tr("Set up phone...", "tools.menu.setup_phone"), this);
    actionSetupPhone->setMenuRole(QAction::NoRole);
    connect(actionSetupPhone, &QAction::triggered, this, &MainWindow::openSetupPhone);

    // Per-device settings belong to the control center; the global ones are in Settings.
    connect(ui->actionDevice_settings, &QAction::triggered, this,
            [this]() { openDeviceSettings(currentDeviceId); });
    ui->actionDevice_settings->setToolTip(tr("Settings of this device", "act.device_settings.tip"));

    // Menus
    ui->menuDevice->addSeparator();
    ui->menuDevice->addAction(actionHome);
    actionHomeLauncher = new QAction(tr("Add Home launcher", "cc.act.add_home"), this);
    actionHomeLauncher->setMenuRole(QAction::NoRole);
    actionPair = new QAction(tr("Pair", "cc.act.pair"), this);
    actionPair->setMenuRole(QAction::NoRole);
    connect(actionPair, &QAction::triggered, this, [this]() {
        if (devicePairButton != nullptr)
            devicePairButton->click();
    });
    // Emulator power. Option held at the click: kill instead of stop, start without a window instead of with one.
    actionEmulator = new QAction(tr("Start", "cc.act.emu_start"), this);
    actionEmulator->setMenuRole(QAction::NoRole);
    connect(actionEmulator, &QAction::triggered, this, [this]() {
        const bool alt = QGuiApplication::keyboardModifiers().testFlag(Qt::AltModifier);
        emulatorPower(alt);
    });
    actionEmulatorAlt = new QAction(tr("Start emulator without window", "maint.start.headless.menu"), this);
    actionEmulatorAlt->setMenuRole(QAction::NoRole);
    connect(actionEmulatorAlt, &QAction::triggered, this, [this]() { emulatorPower(true); });
    connect(actionHomeLauncher, &QAction::triggered, this,
            [this]() { toggleHomeLauncher(boundDeviceId.isEmpty() ? currentDeviceId : boundDeviceId); });
    ui->menuDevice->addAction(actionHomeLauncher);
    ui->menuDevice->addAction(actionPair);
    ui->menuDevice->addAction(actionEmulator);
    ui->menuDevice->addAction(actionEmulatorAlt);
    // The state can change outside the app (the user deletes the launcher): read it on open.
    connect(ui->menuDevice, &QMenu::aboutToShow, this, [this]() { refreshHomeLauncherUi(QString()); });
    ui->menuDevice->addAction(actionControlCenter);
    ui->menuDevice->addAction(ui->actionDevice_settings);
    ui->menuHelp->insertAction(ui->actionAbout, actionCheckTools);
    ui->menuHelp->insertAction(ui->actionAbout, actionSetupPhone);
    ui->menuHelp->insertSeparator(ui->actionAbout);

    // Housekeeping of the whole device: caches, the temporary folder and, for an emulator, a wipe.
    actionClearCache = new QAction(tr("Clear cache", "maint.cache"), this);
    actionClearCache->setToolTip(tr("Clear the cache of every app on this device", "maint.cache.tip"));
    actionClearCache->setMenuRole(QAction::NoRole);
    actionClearCache->setIcon(style()->standardIcon(QStyle::SP_TrashIcon));
    connect(actionClearCache, &QAction::triggered, this, [this]() { runMaintenance(DeviceMaintenance::Action::ClearCache); });
    actionClearTmp = new QAction(tr("Clear temporary folder", "maint.tmp"), this);
    actionClearTmp->setToolTip(tr("Empty /data/local/tmp on this device", "maint.tmp.tip"));
    actionClearTmp->setMenuRole(QAction::NoRole);
    actionClearTmp->setIcon(style()->standardIcon(QStyle::SP_DirIcon));
    connect(actionClearTmp, &QAction::triggered, this, [this]() { runMaintenance(DeviceMaintenance::Action::ClearTmp); });
    actionWipe = new QAction(tr("Wipe emulator...", "maint.wipe"), this);
    actionWipe->setToolTip(tr("Erase all the data of this emulator (emulators only)", "maint.wipe.tip"));
    actionWipe->setMenuRole(QAction::NoRole);
    actionWipe->setIcon(style()->standardIcon(QStyle::SP_MessageBoxCritical));
    actionReboot = new QAction(tr("Restart device", "maint.reboot"), this);
    actionReboot->setToolTip(tr("Restart this device", "maint.reboot.tip"));
    actionReboot->setMenuRole(QAction::NoRole);
    actionReboot->setIcon(style()->standardIcon(QStyle::SP_BrowserReload));
    connect(actionReboot, &QAction::triggered, this, [this]() { runMaintenance(DeviceMaintenance::Action::Reboot); });
    connect(actionWipe, &QAction::triggered, this, [this]() { runMaintenance(DeviceMaintenance::Action::WipeEmulator); });
    ui->menuDevice->addSeparator();
    ui->menuDevice->addAction(actionClearCache);
    ui->menuDevice->addAction(actionClearTmp);
    ui->menuDevice->addAction(actionReboot);
    ui->menuDevice->addAction(actionWipe);
    refreshMaintenanceActions();

    // Global controls stay on the left; device-specific casting, audio, notification and
    // settings actions are grouped on the right, matching the control-center header.
    const QList<QAction *> oldToolbarActions = ui->toolBar->actions();
    for (QAction *action : oldToolbarActions)
        ui->toolBar->removeAction(action);

    ui->toolBar->addAction(ui->actionReload_list);
    ui->toolBar->addAction(ui->actionSettings);

    auto *spacer = new QWidget(ui->toolBar);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    spacer->setMinimumWidth(0);
    ui->toolBar->addWidget(spacer);

    ui->toolBar->addAction(actionHome);
    ui->toolBar->addAction(ui->actionCast_main_screen);
    ui->toolBar->addAction(ui->actionCast_virtual_desktop_size_screen);
    ui->toolBar->addAction(ui->actionSound);
    ui->toolBar->addAction(ui->actionNotifications);
    // Device actions grouped by kind, safest on the left, most dangerous on the right.
    ui->toolBar->addSeparator();
    ui->toolBar->addAction(actionHomeLauncher);
    ui->toolBar->addSeparator();
    ui->toolBar->addAction(actionClearCache);
    ui->toolBar->addAction(actionClearTmp);
    ui->toolBar->addSeparator();
    ui->toolBar->addAction(actionPair);
    ui->toolBar->addSeparator();
    ui->toolBar->addAction(actionEmulator);
    ui->toolBar->addAction(actionReboot);
    ui->toolBar->addSeparator();
    ui->toolBar->addAction(actionWipe);
    ui->toolBar->addSeparator();
    ui->toolBar->addAction(ui->actionDevice_settings);
    for (QAction *action : ui->toolBar->actions()) {
        if (QWidget *button = ui->toolBar->widgetForAction(action))
            button->setAccessibleName(action->toolTip().isEmpty() ? action->text() : action->toolTip());
    }
#ifdef Q_OS_MACOS
    // macOS shows these actions in a native NSToolbar (setupMacChrome); the Qt bar goes away.
    removeToolBar(ui->toolBar);
#endif
}

void MainWindow::buildMainUi()
{
    QWidget *central = ui->centralwidget;

    // Home tab header: battery + status strip. The old devices combo stays only as a hidden
    // model of the current device (its signals drive device selection); it is not shown.
    headerWidget = new QWidget(central);
    auto *headerLayout = new QVBoxLayout(headerWidget);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(8);
    auto *row = new QHBoxLayout;
    row->setSpacing(8);
    headerLayout->addLayout(row);
    ui->mainLayout->removeWidget(ui->devices);
    ui->devices->hide();
    batteryLabel = new QLabel(headerWidget);
    batteryLabel->setTextFormat(Qt::PlainText);
    batteryLabel->setVisible(false);
    batteryLabel->setMinimumWidth(0);
    row->addStretch(1);
    row->addWidget(batteryLabel);
    statusStrip = new DeviceStatusWidget(headerWidget);
    statusStrip->setDevice(nullptr);
    headerLayout->addWidget(statusStrip);
    headerWidget->hide();

    // Search
    searchEdit = new QLineEdit(central);
    searchEdit->setPlaceholderText(tr("Search apps", "main.search.placeholder"));
    searchEdit->setAccessibleName(tr("Search apps", "main.search.placeholder"));
    searchEdit->setClearButtonEnabled(true);
    searchIconAction = searchEdit->addAction(QIcon(), QLineEdit::LeadingPosition);
    searchEdit->installEventFilter(this);
    // Qt creates the inner buttons in action order: the clear button first, then the lens.
    const QList<QToolButton *> inner = searchEdit->findChildren<QToolButton *>();
    if (inner.size() == 2) {
        inner.at(0)->setAccessibleName(tr("Clear search", "main.search.clear"));
        inner.at(1)->setAccessibleName(tr("Search apps", "main.search.placeholder"));
    }
    filterTimer.setSingleShot(true);
    filterTimer.setInterval(kFilterDelayMs);
    connect(&filterTimer, &QTimer::timeout, this, &MainWindow::applyFilter);
    connect(searchEdit, &QLineEdit::textChanged, this, [this]() { filterTimer.start(); });
    connect(searchEdit, &QLineEdit::returnPressed, this, [this]() {
        applyFilter();
        const QList<AppButton *> list = visibleAppButtons();
        if (!list.isEmpty())
            setCurrentAppButton(currentApp ? currentApp.data() : list.first(), true);
    });

    // Grid and empty state share one slot under the search field.
    pages = new QStackedWidget(central);
    ui->mainLayout->removeWidget(ui->scrollArea);
    pages->addWidget(ui->scrollArea);
    buildEmptyPage();
    pages->addWidget(emptyRoot);

    // Root of the control center: device list <-> device view (Home + settings tabs).
    buildCenterPages(central);

    // Footer
    footerCount = new QLabel;
    footerCount->setTextFormat(Qt::PlainText);
    statusBar()->addPermanentWidget(footerCount);
#ifdef Q_OS_MACOS
    // The window is translucent (sidebar vibrancy): bars paint their own opaque fill.
    statusBar()->setAutoFillBackground(true);
    ui->toolBar->setAutoFillBackground(true);
#endif
#ifdef Q_OS_MAC
    statusBar()->setSizeGripEnabled(false);
#endif

    // Keyboard (design 4.4). Esc and the arrows are handled in keyPressEvent / eventFilter.
    new QShortcut(QKeySequence::Find, this, [this]() { focusSearch(); });
#ifndef Q_OS_MACOS
    // On macOS "Close Window" (Cmd+W) is a File menu action, see buildActions().
    new QShortcut(QKeySequence::Close, this, [this]() { close(); });
#endif
    new QShortcut(QKeySequence(QStringLiteral("Ctrl+R")), this, [this]() { refreshAppList(); });

    if (QPushButton *stripButton = statusStrip->findChild<QPushButton *>())
        QWidget::setTabOrder(statusStrip, stripButton), QWidget::setTabOrder(stripButton, searchEdit);
    else
        QWidget::setTabOrder(statusStrip, searchEdit);
}

void MainWindow::buildCenterPages(QWidget *parent)
{
    // Two panes: device sidebar on the left, selected device on the right.
    centerRoot = new QWidget(parent);
    auto *rootLayout = new QHBoxLayout(centerRoot);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);
    ui->mainLayout->addWidget(centerRoot, 1);

    // The sidebar and the detail pane are flush with the window edges.
    ui->mainLayout->setContentsMargins(0, 0, 0, 0);
    ui->mainLayout->setSpacing(0);

    // ---------------------------------------------------------------- Device sidebar
    auto *sidebar = new DeviceSurface(FupTheme::Token::SidebarFallback, centerRoot);
    sidebar->setObjectName(QStringLiteral("deviceSidebar"));
    sidebar->setFixedWidth(kSidebarWidth);
    sidebar->setEdges(Qt::RightEdge);
#ifdef Q_OS_MACOS
    // Sidebar vibrancy. MacMaterial is a child of the sidebar and follows show/hide/resize,
    // light/dark and "Reduce transparency"; while it is active the sidebar paints nothing, and
    // when it cannot be created the solid FupTheme fallback stays.
    auto *sidebarMaterial = new MacMaterial(sidebar, mac_effects::Material::Sidebar,
                                            mac_effects::Blending::BehindWindow, 0, QMargins(0, 0, 1, 0));
    connect(sidebarMaterial, &MacMaterial::activeChanged, sidebar,
            [sidebar](bool active) { sidebar->setTransparent(active); });
    sidebar->setTransparent(sidebarMaterial->isActive());
#endif
    auto *listLayout = new QVBoxLayout(sidebar);
    sidebarLayout = listLayout;
    listLayout->setContentsMargins(0, 14, 1, 8);
    listLayout->setSpacing(6);

    auto *listHeader = new QHBoxLayout;
    listHeader->setContentsMargins(20, 0, 8, 0);
    listHeader->setSpacing(0);
    auto *titleColumn = new QVBoxLayout;
    titleColumn->setSpacing(0);
    auto *listTitle = new FupLabel(tr("Devices", "cc.list.name"), FupTheme::Role::LargeTitle, sidebar);
    listTitle->setOnMaterial(true);
    listTitle->setMaxLines(1);
    listSummary = new FupLabel(QString(), FupTheme::Role::Caption, sidebar);
    listSummary->setToken(FupTheme::Token::SecondaryLabel);
    listSummary->setOnMaterial(true);
    listSummary->setMaxLines(1);
    titleColumn->addWidget(listTitle);
    titleColumn->addWidget(listSummary);
    listHeader->addLayout(titleColumn, 1);
    auto *addButton = new FupButton(QString(), FupButton::Variant::Tertiary, sidebar);
    addButton->setIconName(QStringLiteral("plus"));
    addButton->setIconOnly(true);
    addButton->setAccessibleLabel(tr("Add device", "cc.act.add_device"));
    addButton->setToolTip(tr("Add device", "cc.act.add_device"));
    connect(addButton, &FupButton::clicked, this, [this, addButton]() {
        const QColor iconColor = addButton->palette().color(QPalette::WindowText);
        QMenu menu(addButton);
        menu.addAction(FupIcon::icon(QStringLiteral("usb-cable"), 16, iconColor),
                       tr("Add over USB...", "cc.add.usb"), this, &MainWindow::openSetupPhone);
        menu.addAction(FupIcon::icon(QStringLiteral("wifi"), 16, iconColor),
                       tr("Add over Wi-Fi...", "cc.add.wifi"), this, &MainWindow::openWifiPairing);
        menu.addAction(FupIcon::icon(QStringLiteral("link"), 16, iconColor),
                       tr("Connect adb over Wi-Fi...", "cc.add.adbwifi"), this, [this]() {
                           AdbWifiDialog dialog(config.adbPath(), QString(), QString(), this);
                           dialog.exec();
                       });
        menu.exec(addButton->mapToGlobal(QPoint(0, addButton->height())));
    });
    listHeader->addWidget(addButton, 0, Qt::AlignTop);
    auto *settingsButton = new FupButton(QString(), FupButton::Variant::Tertiary, sidebar);
    settingsButton->setIconName(QStringLiteral("gear"));
    settingsButton->setIconOnly(true);
    const QString settingsText = ui->actionSettings->text().remove(QLatin1Char('&')).remove(QStringLiteral("..."));
    settingsButton->setAccessibleLabel(settingsText);
    settingsButton->setToolTip(settingsText);
    connect(settingsButton, &FupButton::clicked, this, [this]() { ui->actionSettings->trigger(); });
    listHeader->addWidget(settingsButton, 0, Qt::AlignTop);
    listLayout->addLayout(listHeader);

    centerList = new QListWidget(sidebar);
    centerList->setObjectName(QStringLiteral("deviceList"));
    centerList->setAccessibleName(tr("Devices", "cc.list.name"));
    centerList->setSelectionMode(QAbstractItemView::SingleSelection);
    centerList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    centerList->setUniformItemSizes(true);
    centerList->setAlternatingRowColors(false);
    // The cards paint their own selection, hover and press; the list only hosts them.
    DeviceCardWidget::installListStyle(centerList);
    connect(centerList, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        if (item != nullptr)
            enterDevice(item->data(Qt::UserRole).toString());
    });
    connect(centerList, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
        if (item != nullptr)
            enterDevice(item->data(Qt::UserRole).toString());
    });
    centerList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(centerList, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        QListWidgetItem *item = centerList->itemAt(pos);
        if (item == nullptr || !nativeLaunchers || !nativeLaunchers->isSupported())
            return;
        const QString id = item->data(Qt::UserRole).toString();
        QMenu menu(this);
        menu.addAction(nativeLaunchers->hasHomeLauncher(id) ? tr("Remove Home launcher", "cc.act.remove_home")
                                                            : tr("Add Home launcher", "cc.act.add_home"),
                       this, [this, id]() { toggleHomeLauncher(id); });
        menu.exec(centerList->viewport()->mapToGlobal(pos));
    });
    listLayout->addWidget(centerList, 1);

    auto *emptyState = new DeviceEmptyState(QStringLiteral("phone"), tr("No devices yet", "cc.empty.title"),
                                            tr("Connect a phone and it will appear here.", "cc.empty.body"),
                                            tr("Configure phone...", "cc.empty.setup"), sidebar);
    connect(emptyState, &DeviceEmptyState::actionRequested, this, &MainWindow::openSetupPhone);
    centerEmpty = emptyState;
    listLayout->addWidget(centerEmpty, 1);
    rootLayout->addWidget(sidebar);

    // ---------------------------------------------------------------- Device detail pane
    auto *detailSurface = new DeviceSurface(FupTheme::Token::Background, centerRoot);
    auto *detailLayout = new QVBoxLayout(detailSurface);
    detailPaneLayout = detailLayout;
    detailLayout->setContentsMargins(0, 0, 0, 0);
    detailLayout->setSpacing(0);
    viewHost = new QStackedWidget(detailSurface);
    detailLayout->addWidget(viewHost);
    rootLayout->addWidget(detailSurface, 1);

    viewPlaceholder = new DeviceEmptyState(QStringLiteral("phone"), QString(),
                                           tr("Connect a phone to see its apps and settings.", "cc.connect_device"),
                                           QString(), viewHost);
    viewHost->addWidget(viewPlaceholder);

    devicePage = new QWidget(viewHost);
    auto *deviceLayout = new QVBoxLayout(devicePage);
    deviceLayout->setContentsMargins(20, 14, 20, 0);
    deviceLayout->setSpacing(12);

    // Header banner: icon 56, name, id, status badges and the main action.
    viewHeader = new DeviceHeaderSurface(devicePage);
    const int shadow = FupShadow::margin(FupTheme::Elevation::E1);
    auto *viewHeaderLayout = new QHBoxLayout(viewHeader);
    viewHeaderLayout->setContentsMargins(shadow + 16, shadow / 2 + 14, shadow + 12, shadow + 14);
    viewHeaderLayout->setSpacing(14);
    viewIcon = new QLabel(viewHeader);
    viewIcon->setFixedSize(56, 56);
    viewIcon->setAlignment(Qt::AlignCenter);
    viewHeaderLayout->addWidget(viewIcon, 0, Qt::AlignVCenter);
    auto *nameColumn = new QVBoxLayout;
    nameColumn->setSpacing(2);
    viewName = new FupLabel(QString(), FupTheme::Role::Title, viewHeader);
    viewName->setMaxLines(1);
    viewId = new FupLabel(QString(), FupTheme::Role::Callout, viewHeader);
    viewId->setToken(FupTheme::Token::SecondaryLabel);
    viewId->setMaxLines(1);
    auto *badges = new QHBoxLayout;
    badges->setContentsMargins(0, 4, 0, 0);
    badges->setSpacing(6);
    viewState = new FupBadge(QString(), FupBadge::Tone::Neutral, viewHeader);
    viewTransport = new FupBadge(QString(), FupBadge::Tone::Neutral, viewHeader);
    badges->addWidget(viewState);
    badges->addWidget(viewTransport);
    badges->addStretch(1);
    nameColumn->addWidget(viewName);
    nameColumn->addWidget(viewId);
    nameColumn->addLayout(badges);
    viewHeaderLayout->addLayout(nameColumn, 1);
    viewReconnect = new FupButton(tr("Reconnect", "cc.act.reconnect"), FupButton::Variant::Secondary, viewHeader);
    viewReconnect->setIconName(QStringLiteral("refresh"));
    connect(viewReconnect, &FupButton::clicked, this, [this]() { reconnectDevice(boundDeviceId); });
    viewHeaderLayout->addWidget(viewReconnect, 0, Qt::AlignVCenter);
    deviceLayout->addWidget(viewHeader);
    deviceLayout->addWidget(searchEdit);
    deviceLayout->addWidget(pages, 1);

    // Device-specific tabs live in the settings dialog, not beside the Home content.
    DeviceSettingsPanel::setAppProvider([this](const QString &deviceId) {
        QList<DeviceSettingsPanel::AppEntry> apps;
        Device *dev = devicesManager != nullptr ? devicesManager->get(deviceId) : nullptr;
        if (dev != nullptr) {
            foreach (LauncherInfo *info, dev->launchers())
                apps.append({info->pkgId, info->label});
        }
        return apps;
    });
    devicePanel = new DeviceSettingsPanel(&config, this);
    devicePanel->hide();
    connect(devicePanel, &DeviceSettingsPanel::configureHomeRequested, this, &MainWindow::configureHome);
    connect(devicePanel, &DeviceSettingsPanel::homeSettingsApplied, this, [this](const QString &deviceId) {
        if (LaunchpadWindow *home = launchpads.value(deviceId).data())
            home->reloadSettings();
    });
    connect(devicePanel, &DeviceSettingsPanel::homeLauncherRequested, this,
            [this](const QString &deviceId) { toggleHomeLauncher(deviceId); });
    connect(devicePanel, &DeviceSettingsPanel::reconnectRequested, this, &MainWindow::reconnectDevice);
    connect(devicePanel, &DeviceSettingsPanel::forgetClicked, this, &MainWindow::confirmForgetDevice);

    auto *deviceInfoPage = new QWidget;
    auto *deviceInfoLayout = new QVBoxLayout(deviceInfoPage);
    deviceInfoLayout->setContentsMargins(0, 0, 0, 0);
    deviceInfoLayout->setSpacing(10);

    auto *nameRow = new QHBoxLayout;
    auto *nameCaption = new QLabel(tr("Name", "cc.name.label"), deviceInfoPage);
    deviceNameEdit = new QLineEdit(deviceInfoPage);
    deviceNameEdit->setMaxLength(DeviceProfiles::kMaxNameLength);
    deviceNameEdit->setPlaceholderText(tr("Device name", "cc.name.placeholder"));
    nameCaption->setBuddy(deviceNameEdit);
    auto *resetNameButton = new QPushButton(tr("Reset name", "cc.name.reset"), deviceInfoPage);
    connect(resetNameButton, &QPushButton::clicked, this, [this]() {
        if (boundDeviceId.isEmpty() || profiles == nullptr)
            return;
        deviceNameEdit->setModified(false);
        deviceNameEdit->clear();
        profiles->setProfile(boundDeviceId, QString(), profiles->iconPath(boundDeviceId));
    });
    nameRow->addWidget(nameCaption);
    nameRow->addWidget(deviceNameEdit, 1);
    nameRow->addWidget(resetNameButton);
    deviceInfoLayout->addLayout(nameRow);
    connect(deviceNameEdit, &QLineEdit::editingFinished, this, &MainWindow::commitDeviceName);

    auto *form = new QFormLayout;
    form->setLabelAlignment(Qt::AlignLeft);
    deviceConnValue = new QLabel(deviceInfoPage);
    deviceConnValue->setTextFormat(Qt::PlainText);
    deviceModelValue = new QLabel(deviceInfoPage);
    deviceModelValue->setTextFormat(Qt::PlainText);
    deviceIdValue = new QLabel(deviceInfoPage);
    deviceIdValue->setTextFormat(Qt::PlainText);
    deviceIdValue->setTextInteractionFlags(Qt::TextSelectableByMouse);
    form->addRow(tr("Connection", "cc.f.connection"), deviceConnValue);
    form->addRow(tr("Model", "cc.f.model"), deviceModelValue);
    form->addRow(tr("Identifier", "cc.f.id"), deviceIdValue);
    deviceInfoLayout->addLayout(form);

    auto *connRow = new QHBoxLayout;
    // Reconnect lives once in the header and once under Advanced > Connection; not repeated here.
    devicePairButton = new QPushButton(tr("Pair", "cc.act.pair"), deviceInfoPage);
    connect(devicePairButton, &QPushButton::clicked, this, [this]() {
        if (Device *dev = devicesManager != nullptr ? devicesManager->get(boundDeviceId) : nullptr) {
            if (dev->pairingState() == Device::PairingState::Paired)
                dev->unpair();
            else
                dev->pairFromUser();
        }
    });
    connRow->addWidget(devicePairButton);
    connRow->addStretch(1);
    deviceInfoLayout->addLayout(connRow);
    deviceInfoLayout->addStretch(1);
    devicePanel->setGeneralPage(deviceInfoPage);

    viewHost->addWidget(devicePage);
    viewHost->setCurrentWidget(viewPlaceholder);

    // A wider default so the sidebar and the five tabs fit comfortably.
    resize(qMax(width(), 1080), qMax(height(), 700));
}

void MainWindow::updateCenterRow(QListWidgetItem *item)
{
    if (item == nullptr || centerList == nullptr || profiles == nullptr)
        return;
    updateCenterRow(item, deviceSnapshot(item->data(Qt::UserRole).toString()));
}

void MainWindow::updateCenterRow(QListWidgetItem *item, const DeviceInfoSnapshot &s)
{
    if (item == nullptr || centerList == nullptr || profiles == nullptr)
        return;
    const QString id = item->data(Qt::UserRole).toString();
    auto *card = qobject_cast<DeviceCardWidget *>(centerList->itemWidget(item));
    if (card == nullptr)
        return;
    const QString name = deviceDisplayName(id);
    const QDateTime seen = s.lastSeen.isValid() ? s.lastSeen : profiles->lastSeen(id);
    const qreal dpr = devicePixelRatioF();
    const QPixmap icon = deviceIcon(id, DeviceCardWidget::kIconSize, dpr);
    card->setContent(s, name, icon, seen);
    requestBrand(id);
    const brand_catalog::Brand brand = deviceBrand(id);
    const QPixmap logo = brandLogos != nullptr && brand.isValid() ? brandLogos->pixmap(brand.id, 32, dpr) : QPixmap();
    card->setBackdrop(wallpaperImage(id), DeviceCardWidget::brandColor(brand.id), logo,
                      brand.isValid() ? brand.name : QString());
    card->setSelected(id == boundDeviceId || (boundDeviceId.isEmpty() && id == currentDeviceId));
    item->setData(Qt::AccessibleTextRole, DeviceCardWidget::accessibleSummary(s, name, seen));
    item->setToolTip(name);
}

void MainWindow::rebuildDeviceList()
{
    rebuildDeviceList(allSnapshots());
}

void MainWindow::rebuildDeviceList(QList<DeviceInfoSnapshot> snaps)
{
    if (centerList == nullptr || profiles == nullptr)
        return;
    std::stable_sort(snaps.begin(), snaps.end(), [this](const DeviceInfoSnapshot &a, const DeviceInfoSnapshot &b) {
        if (a.connected != b.connected)
            return a.connected;
        const QDateTime sa = a.lastSeen.isValid() ? a.lastSeen : profiles->lastSeen(a.id);
        const QDateTime sb = b.lastSeen.isValid() ? b.lastSeen : profiles->lastSeen(b.id);
        if (sa != sb)
            return sa > sb;
        return deviceDisplayName(a.id).localeAwareCompare(deviceDisplayName(b.id)) < 0;
    });
    centerList->clear();
    for (const DeviceInfoSnapshot &s : snaps) {
        auto *item = new QListWidgetItem(centerList);
        item->setData(Qt::UserRole, s.id);
        item->setSizeHint(QSize(0, DeviceCardWidget::kHeight));
        auto *card = new DeviceCardWidget(centerList);
        connect(card, &DeviceCardWidget::adbWifiRequested, this, &MainWindow::openAdbWifiLinker);
        centerList->setItemWidget(item, card);
        updateCenterRow(item, s);
    }
    const bool empty = snaps.isEmpty();
    if (listSummary != nullptr) {
        int live = 0;
        for (const DeviceInfoSnapshot &snapshot : qAsConst(snaps))
            live += snapshot.connected ? 1 : 0;
        listSummary->setText(tr("%1 of %2 connected", "cc.list.summary").arg(live).arg(snaps.size()));
        listSummary->setVisible(!empty);
    }
    centerList->setVisible(!empty);
    if (centerEmpty != nullptr)
        centerEmpty->setVisible(empty);
    // The right pane invites to connect a phone while the list is empty, and to pick one otherwise.
    if (auto *placeholder = qobject_cast<DeviceEmptyState *>(viewPlaceholder))
        placeholder->setBody(empty ? tr("Connect a phone to see its apps and settings.", "cc.connect_device")
                                   : tr("Select a device to see its apps and settings.", "cc.select_device"));
    const QString selectedId = preferredDeviceId();
    for (int i = 0; i < centerList->count(); ++i) {
        if (centerList->item(i)->data(Qt::UserRole).toString() == selectedId) {
            const QSignalBlocker blocker(centerList);
            centerList->setCurrentRow(i);
            break;
        }
    }
    // First device that appears (or cold start before adb answered): show it on the right.
    if (viewHost != nullptr && viewHost->currentWidget() == viewPlaceholder && !snaps.isEmpty()) {
        const QString id = !selectedId.isEmpty() ? selectedId : snaps.first().id;
        if (boundDeviceId != id) {
            QTimer::singleShot(0, this, [this, id]() {
                if (boundDeviceId != id && profiles != nullptr && profiles->knownDeviceIds().contains(id))
                    enterDevice(id);
                else if (boundDeviceId == id && viewHost != nullptr && devicePage != nullptr)
                    viewHost->setCurrentWidget(devicePage);
            });
        } else {
            viewHost->setCurrentWidget(devicePage);
        }
    }
}

void MainWindow::refreshMainCenterCard(const QString &deviceId)
{
    if (centerList == nullptr || deviceId.isEmpty())
        return;
    for (int i = 0; i < centerList->count(); ++i) {
        QListWidgetItem *item = centerList->item(i);
        if (item->data(Qt::UserRole).toString() == deviceId) {
            updateCenterRow(item);
            // Connected phones stay on top: a phone that came or went moves, so rebuild in that case.
            bool seenOffline = false;
            for (int j = 0; j < centerList->count(); ++j) {
                const bool connected = deviceSnapshot(centerList->item(j)->data(Qt::UserRole).toString()).connected;
                if (connected && seenOffline) {
                    rebuildDeviceList();
                    return;
                }
                seenOffline = seenOffline || !connected;
            }
            return;
        }
    }
    rebuildDeviceList();
}

QString MainWindow::preferredDeviceId() const
{
    if (!boundDeviceId.isEmpty())
        return boundDeviceId;
    const QString remembered = Config::readSetting(QStringLiteral("ui/lastDevice"), QString()).toString();
    if (!remembered.isEmpty() && profiles != nullptr && profiles->knownDeviceIds().contains(remembered))
        return remembered;
    return currentDeviceId;
}

void MainWindow::showListPage()
{
    commitDeviceName();
    rebuildDeviceList();
    if (viewHost == nullptr)
        return;
    QString id = preferredDeviceId();
    if (id.isEmpty() && profiles != nullptr) {
        const QList<DeviceInfoSnapshot> snaps = allSnapshots();
        if (!snaps.isEmpty())
            id = snaps.first().id;
    }
    if (!id.isEmpty()) {
        if (boundDeviceId != id) {
            enterDevice(id);
            return;
        }
        viewHost->setCurrentWidget(devicePage);
    } else {
        viewHost->setCurrentWidget(viewPlaceholder);
    }
}

void MainWindow::refreshDeviceView()
{
    refreshMaintenanceActions();
    if (devicePage == nullptr || viewName == nullptr || profiles == nullptr)
        return;
    const QString id = boundDeviceId.isEmpty() ? currentDeviceId : boundDeviceId;
    if (id.isEmpty()) {
        if (viewHost != nullptr)
            viewHost->setCurrentWidget(viewPlaceholder);
        return;
    }
    refreshDeviceView(id, deviceSnapshot(id));
}

// Actions of the selected device that live in the toolbar: launcher, pairing, emulator power.
void MainWindow::refreshDeviceActions(const QString &id, const DeviceInfoSnapshot &s)
{
    if (actionPair == nullptr)
        return;
    const QColor fg = palette().color(QPalette::WindowText);
    // Launcher (text and visibility come from refreshHomeLauncherUi; the rest follows the state).
    actionHomeLauncher->setToolTip(s.hasHomeLauncher
        ? tr("Remove the desktop launcher that opens the Home of this phone", "cc.tip.remove_launcher")
        : tr("Create a desktop launcher that opens the Home of this phone", "cc.tip.add_launcher"));
    actionHomeLauncher->setIcon(FupIcon::icon(s.hasHomeLauncher ? QStringLiteral("minus") : QStringLiteral("launcher-add"), 18, fg));
    // Pair / Unpair, same as the button of the General page.
    actionPair->setText(s.paired ? tr("Unpair", "cc.act.unpair") : tr("Pair", "cc.act.pair"));
    actionPair->setToolTip(s.paired ? tr("Unpair this phone", "cc.tip.unpair")
                                    : tr("Pair this phone", "cc.tip.pair"));
    actionPair->setIcon(FupIcon::icon(s.paired ? QStringLiteral("link-broken") : QStringLiteral("link"), 18, fg));
    // Never disabled after unpairing: closing the command channel drops a Wi-Fi phone to "offline".
    actionPair->setEnabled(s.connected || !s.paired);
    // Emulator power: starts the virtual device when it is off, stops it when it is on.
    const bool emulator = DeviceMaintenance::isEmulatorSerial(id);
    const bool on = s.connected;
    const bool canStart = !DeviceMaintenance::findEmulator().isEmpty();
    if (emulator)
        rememberAvdName(id);
    actionEmulator->setText(on ? tr("Stop", "cc.act.emu_stop") : tr("Start", "cc.act.emu_start"));
    actionEmulator->setIcon(FupIcon::icon(on ? QStringLiteral("power") : QStringLiteral("play"), 18, fg));
    actionEmulator->setEnabled(emulator && !emulatorToggleBusy && (on || canStart));
    actionEmulator->setToolTip(!emulator ? tr("Only for an emulator", "cc.tip.emu_only")
                               : on ? tr("Turn this emulator off (hold Option to kill it)", "cc.tip.emu_stop")
                               : canStart ? tr("Turn this emulator on (hold Option to start it without a window)", "cc.tip.emu_start")
                                          : tr("The Android SDK emulator was not found. Set ANDROID_SDK_ROOT.", "cc.tip.emu_unknown"));
    actionEmulatorAlt->setText(on ? tr("Kill emulator...", "maint.kill.menu") : tr("Start emulator without window", "maint.start.headless.menu"));
    actionEmulatorAlt->setEnabled(actionEmulator->isEnabled());
    actionEmulator->setVisible(emulator);
    actionEmulatorAlt->setVisible(emulator);
}

void MainWindow::refreshDeviceView(const QString &id, const DeviceInfoSnapshot &s)
{
    const QString name = deviceDisplayName(id);
    viewName->setText(name);
    viewName->setToolTip(name);
    viewId->setText(id);
    const qreal dpr = devicePixelRatioF();
    viewIcon->setPixmap(deviceIcon(id, 56, dpr));
    viewHeader->setWash(DeviceCardWidget::brandColor(deviceBrand(id).id));

    // Status: glyph and text together (never color alone) plus how the phone is connected.
    const DeviceCardWidget::StateStyle style = DeviceCardWidget::stateStyle(s);
    viewState->setText(style.text);
    viewState->setTone(style.tone);
    viewState->setIconName(style.icon);
    const QDateTime seen = s.lastSeen.isValid() ? s.lastSeen : profiles->lastSeen(id);
    if (s.connected && s.transport != DeviceInfoSnapshot::Transport::None) {
        viewTransport->setText(DeviceCardWidget::connectionText(s));
        viewTransport->setIconName(s.transport == DeviceInfoSnapshot::Transport::Usb ? QStringLiteral("usb-cable")
                                                                                       : QStringLiteral("wifi"));
    } else {
        viewTransport->setText(DeviceCardWidget::lastSeenText(s, seen));
        viewTransport->setIconName(QString());
    }
    viewTransport->show();
    viewReconnect->setVisible(!s.connected);
    refreshDeviceActions(id, s);
    if (deviceIdValue != nullptr)
        deviceIdValue->setText(id);
    if (deviceModelValue != nullptr) {
        const QString model = !s.modelHint.isEmpty() ? s.modelHint : profiles->modelHint(id);
        deviceModelValue->setText(model);
    }
    if (deviceConnValue != nullptr)
        deviceConnValue->setText(DeviceCardWidget::connectionText(s));
    if (deviceNameEdit != nullptr && boundDeviceId == id && !deviceNameEdit->isModified()) {
        deviceNameEdit->setText(profiles->customName(id));
        deviceNameEdit->setPlaceholderText(s.modelHint.isEmpty() ? tr("Device name", "cc.name.placeholder")
                                                                 : s.modelHint);
    }
    if (devicePairButton != nullptr) {
        devicePairButton->setText(s.paired ? tr("Unpair", "cc.act.unpair") : tr("Pair", "cc.act.pair"));
        devicePairButton->setEnabled(s.connected || !s.paired);
    }
    if (devicePanel != nullptr) {
        devicePanel->setDevice(id, s.connected);
        devicePanel->setHomeLauncherState(s.launchersSupported, s.hasHomeLauncher);
    }
}

void MainWindow::commitDeviceName()
{
    if (profiles == nullptr || boundDeviceId.isEmpty() || deviceNameEdit == nullptr || !deviceNameEdit->isModified())
        return;
    const QString typed = DeviceProfiles::sanitizeName(deviceNameEdit->text());
    deviceNameEdit->setModified(false);
    if (typed == profiles->customName(boundDeviceId))
        return;
    profiles->setProfile(boundDeviceId, typed, profiles->iconPath(boundDeviceId));
}

void MainWindow::confirmForgetDevice(const QString &deviceId)
{
    const QString id = deviceId.isEmpty() ? boundDeviceId : deviceId;
    if (id.isEmpty() || profiles == nullptr)
        return;
    const QString name = deviceDisplayName(id);
    QMessageBox box(QMessageBox::Warning, tr("Forget %1?", "cc.forget.title").arg(name),
                    tr("FUP will remove this device from the list and delete its name, icon, pairing, icon cache and "
                       "launchers. The app on the phone is not uninstalled. If it is still connected by USB it will "
                       "reappear as a new device and you will have to pair it again.",
                       "cc.forget.body"),
                    QMessageBox::NoButton, this);
    box.setTextFormat(Qt::PlainText);
    QPushButton *forget = box.addButton(tr("Forget", "cc.forget.ok"), QMessageBox::DestructiveRole);
    QPushButton *cancel = box.addButton(tr("Cancel", "cc.forget.cancel"), QMessageBox::RejectRole);
    box.setDefaultButton(cancel);
    box.setEscapeButton(cancel);
    native_dialogs::exec(&box);
    if (box.clickedButton() != forget)
        return;
    deviceNameEdit->setModified(false);
    boundDeviceId.clear();
    forgetDevice(id);
    showListPage();
}

void MainWindow::enterDevice(const QString &deviceId)
{
    if (deviceId.isEmpty())
        return;
    if (!boundDeviceId.isEmpty() && boundDeviceId != deviceId)
        commitDeviceName();
    int index = -1;
    for (int i = 0; i < ui->devices->count(); ++i) {
        if (ui->devices->itemData(i).toString() == deviceId) {
            index = i;
            break;
        }
    }
    if (index >= 0) {
        if (ui->devices->currentIndex() == index)
            on_devices_currentIndexChanged(index);
        else
            ui->devices->setCurrentIndex(index);  // triggers on_devices_currentIndexChanged
    } else {
        // Known device that is not connected right now.
        if (currentDeviceId != deviceId)
            verifiedDeviceId.clear();
        currentDeviceId = deviceId;
        launchersClearredSlot(deviceId);
        refreshStatusStrip();
        scheduleStateRefresh();
    }
    boundDeviceId = deviceId;
    // The control center opens on this phone next time.
    Config::writeSetting(QStringLiteral("ui/lastDevice"), deviceId);
    if (centerList != nullptr) {
        const QSignalBlocker blocker(centerList);
        for (int i = 0; i < centerList->count(); ++i) {
            QListWidgetItem *item = centerList->item(i);
            auto *card = qobject_cast<DeviceCardWidget *>(centerList->itemWidget(item));
            const bool selected = item->data(Qt::UserRole).toString() == deviceId;
            if (card != nullptr)
                card->setSelected(selected);
            if (selected)
                centerList->setCurrentRow(i);
        }
    }
    if (viewHost != nullptr && devicePage != nullptr)
        viewHost->setCurrentWidget(devicePage);
    refreshDeviceView();
}

void MainWindow::buildEmptyPage()
{
    emptyRoot = new QWidget;
    emptyRoot->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(emptyRoot, &QWidget::customContextMenuRequested, this, [this](const QPoint &p) {
        if (lastState == MainState::NoResults || lastState == MainState::NoApps)
            showGridMenuAt(emptyRoot->mapToGlobal(p));
    });
    auto *layout = new QVBoxLayout(emptyRoot);
    layout->setSpacing(8);
    layout->addStretch(2);
    emptyGlyph = new QLabel(emptyRoot);
    emptyGlyph->setAlignment(Qt::AlignCenter);
    emptyTitle = new QLabel(emptyRoot);
    emptyTitle->setTextFormat(Qt::PlainText);
    emptyTitle->setAlignment(Qt::AlignCenter);
    emptyTitle->setWordWrap(true);
    emptyTitle->setFixedWidth(360);
    QFont titleFont = emptyTitle->font();
    titleFont.setBold(true);
    emptyTitle->setFont(titleFont);
    emptyBody = new QLabel(emptyRoot);
    emptyBody->setTextFormat(Qt::PlainText);
    emptyBody->setAlignment(Qt::AlignCenter);
    emptyBody->setWordWrap(true);
    // A wrapped label needs a definite width or the layout gives it a single line.
    emptyBody->setFixedWidth(360);
    emptyBusy = new QProgressBar(emptyRoot);
    emptyBusy->setRange(0, 0);  // indeterminate
    emptyBusy->setTextVisible(false);
    emptyBusy->setMaximumWidth(240);
    emptyBusy->setAccessibleName(tr("Loading apps...", "empty.loading.title"));
    emptyPrimary = new FupButton(QString(), FupButton::Variant::Primary, emptyRoot);
    emptySecondary = new FupButton(QString(), FupButton::Variant::Secondary, emptyRoot);
    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(8);
    buttons->addStretch(1);
    buttons->addWidget(emptyPrimary);
    buttons->addWidget(emptySecondary);
    buttons->addStretch(1);
    layout->addWidget(emptyGlyph);
    layout->addWidget(emptyTitle, 0, Qt::AlignHCenter);
    layout->addWidget(emptyBody, 0, Qt::AlignHCenter);
    layout->addWidget(emptyBusy, 0, Qt::AlignHCenter);
    layout->addLayout(buttons);
    layout->addStretch(3);

    connect(emptyPrimary, &FupButton::clicked, this, [this]() {
        switch (lastState) {
        case MainState::Tools:
        case MainState::ToolsFix: openToolsCheck(); break;
        case MainState::NoDevice: openSetupPhone(); break;
        case MainState::Unauthorized: loadDevices(); break;
        case MainState::NoApps: refreshAppList(); break;
        case MainState::NoResults: searchEdit->clear(); applyFilter(); searchEdit->setFocus(); break;
        default: break;
        }
    });
    connect(emptySecondary, &FupButton::clicked, this, [this]() {
        if (lastState == MainState::NoDevice)
            loadDevices();
        else if (lastState == MainState::NoApps)
            openSetupPhone();
    });
}

void MainWindow::updateWindowTitle()
{
    // The selected device's name, or the product name when no device is open.
    const QString name = boundDeviceId.isEmpty() ? QString() : deviceDisplayName(boundDeviceId).trimmed();
    const QString title = name.isEmpty() ? QStringLiteral("FUP") : name;
    if (windowTitle() != title)
        setWindowTitle(title);
}

void MainWindow::applyMacInset()
{
#ifdef Q_OS_MACOS
    if (!macChromeReady || sidebarLayout == nullptr || detailPaneLayout == nullptr)
        return;
    // Height of title bar + toolbar over the full-size content view; 52 pt is the unified
    // toolbar of macOS 11 and later when the system cannot say yet.
    int inset = mac_effects::titleBarInset(this);
    if (inset <= 0)
        inset = 52;
    if (inset == macTitleInset)
        return;
    macTitleInset = inset;
    sidebarLayout->setContentsMargins(0, 14 + inset, 1, 8);
    detailPaneLayout->setContentsMargins(0, inset, 0, 0);
#endif
}

void MainWindow::registerMacMenus()
{
#ifdef Q_OS_MACOS
    if (macWindowMenu == nullptr)
        return;
    QString windowTitleText = macWindowMenu->title();
    QString helpTitleText = ui->menuHelp->title();
    mac_effects::registerSystemMenus(windowTitleText.remove(QLatin1Char('&')),
                                     helpTitleText.remove(QLatin1Char('&')));
#endif
}

QList<mac_effects::ToolbarItem> MainWindow::macToolbarItems() const
{
    QList<mac_effects::ToolbarItem> items;
#ifdef Q_OS_MACOS
    // Global actions on the left, the actions of the selected device grouped on the right.
    // Symbols are SF Symbols (template images); fallback images cover macOS before 11.
    const auto button = [&items](const QString &id, QAction *action, const QString &symbol,
                                       const QString &checkedSymbol) {
        mac_effects::ToolbarItem item;
        item.id = id;
        item.label = QString(action->text()).remove(QLatin1Char('&')).remove(QStringLiteral("..."));
        item.toolTip = action->toolTip().isEmpty() ? item.label : action->toolTip();
        item.symbol = symbol;
        item.checkedSymbol = checkedSymbol;
        item.checkable = action->isCheckable();
        item.checked = action->isChecked();
        item.enabled = action->isEnabled();
        QImage image = action->icon().pixmap(QSize(36, 36)).toImage();
        image.setDevicePixelRatio(image.width() >= 36 ? 2.0 : 1.0);  // 18 pt at 2x
        item.fallback = image;
        items.append(item);
    };
    const auto space = [&items](mac_effects::ToolbarItem::Kind kind) {
        mac_effects::ToolbarItem item;
        item.kind = kind;
        items.append(item);
    };
    using Kind = mac_effects::ToolbarItem::Kind;
    button(QStringLiteral("reload"), ui->actionReload_list, QStringLiteral("arrow.clockwise"), QString());
    space(Kind::FlexibleSpace);
    button(QStringLiteral("home"), actionHome, QStringLiteral("square.grid.2x2"), QString());
    button(QStringLiteral("cast_main"), ui->actionCast_main_screen, QStringLiteral("iphone"), QString());
    button(QStringLiteral("cast_virtual"), ui->actionCast_virtual_desktop_size_screen,
           QStringLiteral("display"), QString());
    button(QStringLiteral("sound"), ui->actionSound, QStringLiteral("speaker.slash"),
           QStringLiteral("speaker.wave.2"));
    // Notifications: warning symbol while the phone has not granted notification access.
    Device *dev = const_cast<MainWindow *>(this)->currentDevice();
    if (dev != nullptr && !dev->allowedAccessNotif()) {
        button(QStringLiteral("notifications"), ui->actionNotifications,
               QStringLiteral("exclamationmark.triangle"), QStringLiteral("exclamationmark.triangle"));
    } else {
        button(QStringLiteral("notifications"), ui->actionNotifications, QStringLiteral("bell.slash"),
               QStringLiteral("bell"));
    }
    // Device actions grouped by kind, safest on the left, most dangerous on the right.
    space(Kind::Space);
    const bool launcherHas = actionHomeLauncher->text() == tr("Remove Home launcher", "cc.act.remove_home");
    button(QStringLiteral("home_launcher"), actionHomeLauncher, launcherHas ? QStringLiteral("minus.circle") : QStringLiteral("plus.app"), QString());
    items.last().enabled = actionHomeLauncher->isEnabled() && actionHomeLauncher->isVisible();
    space(Kind::Space);
    button(QStringLiteral("clear_cache"), actionClearCache, QStringLiteral("paintbrush"), QString());
    button(QStringLiteral("clear_tmp"), actionClearTmp, QStringLiteral("folder.badge.minus"), QString());
    space(Kind::Space);
    const bool paired = actionPair->text() == tr("Unpair", "cc.act.unpair");
    button(QStringLiteral("pair"), actionPair, paired ? QStringLiteral("fup.link-broken") : QStringLiteral("link"), QString());  // unknown SF name: the action SVG (broken link) is drawn instead
    space(Kind::Space);
    const bool emuOn = actionEmulator->text() == tr("Stop", "cc.act.emu_stop");
    button(QStringLiteral("emulator"), actionEmulator, emuOn ? QStringLiteral("stop.fill") : QStringLiteral("play.fill"), QString());
    button(QStringLiteral("reboot"), actionReboot, QStringLiteral("arrow.counterclockwise"), QString());
    space(Kind::Space);
    button(QStringLiteral("wipe"), actionWipe, QStringLiteral("trash"), QString());
    items.last().destructive = true;
    space(Kind::Space);
    button(QStringLiteral("device_settings"), ui->actionDevice_settings,
           QStringLiteral("slider.horizontal.3"), QString());
#endif
    return items;
}

void MainWindow::setupMacChrome()
{
#ifdef Q_OS_MACOS
    // Why an own NSToolbar and not QMacToolBar (QtMacExtras): QMacToolBarItem has no tooltip,
    // no checked / enabled state, no accessibility text and no template (SF Symbol) images, and
    // QtMacExtras is gone in Qt 6. NSToolbar through mac_effects keeps all of that native.
    winId();  // create the native window now so the chrome is set before the first show
    mac_effects::useUnifiedTitleBar(this, true);

    macToolbarActions.insert(QStringLiteral("reload"), ui->actionReload_list);
    macToolbarActions.insert(QStringLiteral("cast_main"), ui->actionCast_main_screen);
    macToolbarActions.insert(QStringLiteral("cast_virtual"), ui->actionCast_virtual_desktop_size_screen);
    macToolbarActions.insert(QStringLiteral("sound"), ui->actionSound);
    macToolbarActions.insert(QStringLiteral("notifications"), ui->actionNotifications);
    macToolbarActions.insert(QStringLiteral("clear_cache"), actionClearCache);
    macToolbarActions.insert(QStringLiteral("clear_tmp"), actionClearTmp);
    macToolbarActions.insert(QStringLiteral("reboot"), actionReboot);
    macToolbarActions.insert(QStringLiteral("wipe"), actionWipe);
    macToolbarActions.insert(QStringLiteral("home_launcher"), actionHomeLauncher);
    macToolbarActions.insert(QStringLiteral("pair"), actionPair);
    macToolbarActions.insert(QStringLiteral("emulator"), actionEmulator);
    macToolbarActions.insert(QStringLiteral("home"), actionHome);
    macToolbarActions.insert(QStringLiteral("device_settings"), ui->actionDevice_settings);

    const bool installed = mac_effects::installToolbar(this, macToolbarItems(), [this](const QString &id) {
        QAction *action = macToolbarActions.value(id);
        if (action == nullptr)
            return;
        action->trigger();
        syncMacToolbarItem(action);  // re-assert the real state after the click
    });
    if (!installed)
        return;
    // Any change of an action (checked, enabled, icon, text) refreshes its toolbar button.
    for (QAction *action : qAsConst(macToolbarActions))
        connect(action, &QAction::changed, this, [this, action]() { syncMacToolbarItem(action); });
    macChromeReady = true;
    applyMacInset();
#endif
}

void MainWindow::syncMacToolbarItem(QAction *action)
{
#ifdef Q_OS_MACOS
    if (!macChromeReady || action == nullptr)
        return;
    const QString id = macToolbarActions.key(action);
    if (id.isEmpty())
        return;
    const QList<mac_effects::ToolbarItem> items = macToolbarItems();
    for (const mac_effects::ToolbarItem &item : items) {
        if (item.kind == mac_effects::ToolbarItem::Kind::Button && item.id == id) {
            mac_effects::updateToolbarItem(this, item);
            return;
        }
    }
#else
    Q_UNUSED(action);
#endif
}

void MainWindow::refreshThemedIcons()
{
    const QColor fg = palette().color(QPalette::WindowText);
    actionHome->setIcon(iconFromGlyph(gridGlyph, fg));
    actionControlCenter->setIcon(iconFromGlyph(phoneGlyph, fg));
    searchIconAction->setIcon(iconFromGlyph(searchGlyph, popup_style::secondaryText(palette())));
    QPalette secondary = batteryLabel->palette();
    secondary.setColor(QPalette::WindowText, popup_style::secondaryText(palette()));
    batteryLabel->setPalette(secondary);
    const bool dark = isDarkTheme();
    ui->actionReload_list->setIcon(QIcon(dark ? ":/refresh-light" : ":/refresh"));
    ui->actionSound->setIcon(QIcon(dark ? ":/imgs/audio-on-light" : ":/imgs/audio-on.svg"));
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (quitting) {
        QMainWindow::closeEvent(event);
        return;
    }
    // Closing the control center returns FUP to the notification area to keep syncing. The Dock
    // icon belongs to the visible control center; minimizing keeps it.
    event->ignore();
    hide();
    mac_effects::setDockVisible(false);
}

void MainWindow::showEvent(QShowEvent *event)
{
    if (!firstShowHandled) {
        firstShowHandled = true;
        if (width() < 1080 || height() < 700)
            resize(qMax(width(), 1080), qMax(height(), 700));
    }
    QMainWindow::showEvent(event);
    mac_effects::setDockVisible(true);
    applyMacInset();
    // The native menu bar is built lazily; register the Window / Help menus once it exists.
    QTimer::singleShot(0, this, &MainWindow::registerMacMenus);
}

void MainWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange || event->type() == QEvent::ActivationChange) {
        applyMacInset();
        if (isActiveWindow())
            registerMacMenus();
    }
    if (event->type() == QEvent::PaletteChange && actionHome != nullptr) {
        refreshThemedIcons();
        lastStateKey = -1;
        scheduleStateRefresh();
    }
}

void MainWindow::setBatteryLevel(int percent, bool charging)
{
    if (percent < 0 || percent > 100) {
        batteryLabel->clear();
        batteryLabel->setVisible(false);
        return;
    }
    QString text;
    if (charging)
        text = tr("Battery %1% (charging)", "main.battery.charging").arg(percent);
    else if (percent < 20)
        text = tr("Battery %1% (low)", "main.battery.low").arg(percent);
    else
        text = tr("Battery %1%", "main.battery").arg(percent);
    batteryLabel->setText(text);
    batteryLabel->setAccessibleName(text);
    batteryLabel->setVisible(true);
}

void MainWindow::setUnauthorizedDevices(int count)
{
    unauthorizedDevices = qMax(0, count);
    scheduleStateRefresh();
}

void MainWindow::refreshToolsState()
{
    ToolsManager &tools = ToolsManager::instance();
    const bool ready = tools.requiredToolsReady();
    toolsMismatch = !ready && (tools.status(ToolsManager::Scrcpy).versionMismatch
                               || tools.status(ToolsManager::ScrcpyServer).versionMismatch);
    toolsReady = ready;
    scheduleStateRefresh();
}

void MainWindow::restartAppsWait()
{
    appsWait.restart();
    appsWaitTimer.start(kLoadingGraceMs + 200);
}

void MainWindow::refreshAppList()
{
    if (currentDevice() == nullptr)
        return;
    loadedLaunchersDeviceId.clear();
    pendingLaunchersDeviceId = currentDevice()->id();
    restartAppsWait();
    appListRefreshPending = true;
    showTrayInfo(tr("Refreshing app list...", "msg.apps.refreshing"));
    requestAction(Defs::KEY_GET_LAUNCHERS);
    scheduleStateRefresh();
}

void MainWindow::scheduleStateRefresh()
{
    if (stateRefreshQueued)
        return;
    stateRefreshQueued = true;
    QTimer::singleShot(0, this, &MainWindow::updateMainState);
}

void MainWindow::applyFilter()
{
    const QString query = searchEdit->text().trimmed();
    for (int i = 0; i < appsLayout->count(); ++i) {
        AppButton *button = appAt(appsLayout, i);
        if (button == nullptr)
            continue;
        const bool match = query.isEmpty() || button->labelText().contains(query, Qt::CaseInsensitive);
        if (match != button->filterMatch) {
            button->filterMatch = match;
            button->setVisible(match);
        }
    }
    scheduleStateRefresh();
}

QList<AppButton *> MainWindow::visibleAppButtons() const
{
    QList<AppButton *> list;
    for (int i = 0; i < appsLayout->count(); ++i) {
        AppButton *button = appAt(appsLayout, i);
        if (button != nullptr && button->filterMatch)
            list.append(button);
    }
    return list;
}

void MainWindow::updateMainState()
{
    stateRefreshQueued = false;
    updateWindowTitle();
    Device *dev = currentDevice();
    const QString query = searchEdit->text().trimmed();
    const int total = appsLayout->count();
    const QList<AppButton *> visible = visibleAppButtons();
    const int shown = visible.size();

    MainState state;
    if (!toolsReady)
        state = toolsMismatch ? MainState::ToolsFix : MainState::Tools;
    else if (dev == nullptr)
        state = unauthorizedDevices > 0 ? MainState::Unauthorized : MainState::NoDevice;
    else if (!dev->online())
        state = MainState::Offline;
    else if (total == 0)
        state = (loadedLaunchersDeviceId == dev->id()) ? MainState::NoApps
                                                       : MainState::Loading;
    else if (!query.isEmpty() && shown == 0)
        state = MainState::NoResults;
    else
        state = MainState::Grid;

    // The status strip lives hidden: the device header carries the connection state now.
    // The filter is always there on a device's apps view; it only works once the apps are listed.
    const bool appsView = state == MainState::Grid || state == MainState::NoResults || state == MainState::Loading
                          || state == MainState::NoApps || state == MainState::Offline;
    searchEdit->setVisible(appsView);
    searchEdit->setEnabled(state == MainState::Grid || state == MainState::NoResults);
    // A device that is listed but disconnected cannot do anything either.
    const bool deviceUsable = deviceVerified(dev);
    actionHome->setEnabled(deviceUsable);
    // Everything that talks to a phone is disabled, with the reason as tooltip, while none is selected.
    const QString offlineTip = tr("Connect the device to use this", "cc.tip.offline");
    struct DeviceAction { QAction *action; QString tip; };
    const DeviceAction deviceActions[] = {
        {actionHome, tr("Open Home", "home.open.tip")},
        {ui->actionDevice_settings, tr("Settings of this device", "act.device_settings.tip")},
        {ui->actionCast_main_screen, tr("Cast device main screen", "act.cast_main.tip")},
        {ui->actionCast_virtual_desktop_size_screen, tr("Cast virtual screen desktop size", "act.cast_virtual.tip")},
        {ui->actionSound, ui->actionSound->isChecked() ? tr("Stop casting audio", "act.sound.stop.tip")
                                                       : tr("Cast audio", "act.sound.tip")},
        {ui->actionNotifications, dev != nullptr && !dev->allowedAccessNotif()
                                      ? tr("Notifications (the phone has not granted access)", "act.notifications.warn.tip")
                                      : tr("Notifications", "act.notifications")},
        {ui->actionClear_cache, tr("Clear cache", "act.clear_cache")},
    };
    for (const DeviceAction &entry : deviceActions) {
        entry.action->setEnabled(deviceUsable);
        // Toolbar buttons are icon-only: show the shortcut in the tooltip when the action has one.
        QString tip = entry.tip;
        if (!entry.action->shortcut().isEmpty())
            tip += QStringLiteral(" (%1)").arg(entry.action->shortcut().toString(QKeySequence::NativeText));
        entry.action->setToolTip(deviceUsable ? tip : tip + QStringLiteral(" - ") + offlineTip);
    }

    if (total > 0)
        footerCount->setText(query.isEmpty() ? tr("%n app(s)", "main.status.apps", total)
                                             : tr("%1 of %2 apps", "main.status.filtered").arg(shown).arg(total));
    else
        footerCount->clear();

    if (!currentApp || !currentApp->filterMatch)
        setCurrentAppButton(visible.isEmpty() ? nullptr : visible.first(), false);

    refreshMaintenanceActions();
    lastState = state;
    if (state == MainState::Grid) {
        pages->setCurrentIndex(0);
    } else {
        applyEmptyState(state, query);
        pages->setCurrentIndex(1);
    }
    lastStateKey = static_cast<int>(state);
}

void MainWindow::applyEmptyState(MainState state, const QString &query)
{
    QString title;
    QString body;
    QString primary;
    QString secondary;
    int glyph = 0;  // 0 alert, 1 phone, 2 search, -1 none
    bool busy = false;
    switch (state) {
    case MainState::Tools:
        title = tr("Tools are missing", "empty.tools.title");
        body = tr("FUP needs adb and scrcpy to talk to the phone and open its apps.", "empty.tools.body");
        primary = tr("Install tools...", "empty.tools.btn");
        break;
    case MainState::ToolsFix:
        title = tr("The tools need an update", "empty.tools.fix.title");
        body = tr("One of the tools is not compatible with the others. Update it to open apps again.",
                  "empty.tools.fix.body");
        primary = tr("Install tools...", "empty.tools.btn");
        break;
    case MainState::NoDevice:
        glyph = 1;
        title = tr("Connect your phone", "empty.nodevice.title");
        body = tr("Connect it with a USB cable, unlock the screen and accept USB debugging. If this is your first time, the guide explains it step by step.",
                  "empty.nodevice.body");
        primary = tr("Set up phone...", "empty.btn.setup_phone");
        secondary = tr("Check again", "empty.btn.rescan");
        break;
    case MainState::Unauthorized:
        title = tr("Allow this computer on the phone", "empty.unauth.title");
        body = tr("Look at the phone screen and accept \u00abAllow USB debugging?\u00bb.", "empty.unauth.body");
        primary = tr("Check again", "empty.btn.rescan");
        break;
    case MainState::Offline:
        title = tr("Phone offline", "empty.offline.title");
        body = tr("Reconnect the cable or unlock the phone.", "empty.offline.body");
        break;
    case MainState::Loading:
        glyph = -1;
        busy = true;
        title = tr("Loading apps...", "empty.loading.title");
        body = tr("One moment, the phone is sending its list.", "empty.loading.body");
        break;
    case MainState::NoApps:
        title = tr("No apps yet", "empty.noapps.title");
        body = tr("The phone has not sent its list. Check that the FUP app is installed and paired.",
                  "empty.noapps.body");
        primary = tr("Refresh list", "empty.btn.refresh");
        secondary = tr("Set up phone...", "empty.btn.setup_phone");
        break;
    case MainState::NoResults: {
        glyph = 2;
        const QString shown = query.size() > 40 ? query.left(39) + QChar(0x2026) : query;
        title = tr("No results for \u00ab%1\u00bb", "empty.search.title").arg(shown);
        body = tr("Try another name.", "empty.search.body");
        primary = tr("Clear search", "empty.search.btn");
        break;
    }
    case MainState::Grid:
        return;
    }

    const qreal dpr = devicePixelRatioF();
    const QColor muted = popup_style::secondaryText(palette());
    emptyGlyph->setVisible(glyph >= 0);
    if (glyph == 2)
        emptyGlyph->setPixmap(searchGlyph(muted, 32, dpr));
    else if (glyph >= 0)
        emptyGlyph->setPixmap(popup_style::glyph(glyph == 1 ? popup_style::Glyph::Phone : popup_style::Glyph::Alert,
                                                 muted, 32, dpr));
    emptyTitle->setText(title);
    emptyBody->setText(body);
    // Fixed-width wrapped labels need their height set by hand.
    emptyTitle->setMinimumHeight(emptyTitle->heightForWidth(emptyTitle->width()));
    emptyBody->setMinimumHeight(emptyBody->heightForWidth(emptyBody->width()));
    QPalette bodyPalette = emptyBody->palette();
    bodyPalette.setColor(QPalette::WindowText, muted);
    emptyBody->setPalette(bodyPalette);
    emptyBusy->setVisible(busy);
    emptyPrimary->setVisible(!primary.isEmpty());
    emptyPrimary->setText(primary);
    emptySecondary->setVisible(!secondary.isEmpty());
    emptySecondary->setText(secondary);

    if (emptyRoot->accessibleName() != title) {
        emptyRoot->setAccessibleName(title);
        // Announce the new state to screen readers.
        QAccessibleEvent announce(emptyRoot, QAccessible::NameChanged);
        QAccessible::updateAccessibility(&announce);
    }
}

void MainWindow::focusSearch()
{
    if (!searchEdit->isVisible() || !searchEdit->isEnabled())
        return;
    searchEdit->setFocus(Qt::ShortcutFocusReason);
    searchEdit->selectAll();
}

// Roving focus: only the current button of the grid is a tab stop.
void MainWindow::setCurrentAppButton(AppButton *button, bool takeFocus)
{
    if (currentApp && currentApp != button)
        currentApp->setFocusPolicy(Qt::NoFocus);
    currentApp = button;
    if (button == nullptr)
        return;
    button->setFocusPolicy(Qt::StrongFocus);
    QWidget::setTabOrder(searchEdit, button);
    if (takeFocus) {
        button->setFocus(Qt::OtherFocusReason);
        ui->scrollArea->ensureWidgetVisible(button, 0, kCellGap);
    }
}

void MainWindow::moveAppFocus(AppButton *from, int key)
{
    const QList<AppButton *> list = visibleAppButtons();
    if (list.isEmpty())
        return;
    const int index = list.indexOf(from);
    AppButton *target = nullptr;
    switch (key) {
    case Qt::Key_Home: target = list.first(); break;
    case Qt::Key_End: target = list.last(); break;
    case Qt::Key_Left: target = index > 0 ? list.at(index - 1) : nullptr; break;
    case Qt::Key_Right: target = (index >= 0 && index + 1 < list.size()) ? list.at(index + 1) : nullptr; break;
    case Qt::Key_Up:
    case Qt::Key_Down: {
        if (index < 0)
            break;
        // Rows are the distinct y values; pick the closest center in the neighbouring row.
        QList<int> rows;
        for (AppButton *b : list)
            if (!rows.contains(b->y()))
                rows.append(b->y());
        std::sort(rows.begin(), rows.end());
        const int rowIndex = rows.indexOf(from->y()) + (key == Qt::Key_Down ? 1 : -1);
        if (rowIndex < 0 || rowIndex >= rows.size())
            break;
        const int centerX = from->geometry().center().x();
        int best = INT_MAX;
        for (AppButton *b : list) {
            if (b->y() != rows.at(rowIndex))
                continue;
            const int distance = qAbs(b->geometry().center().x() - centerX);
            if (distance < best) {
                best = distance;
                target = b;
            }
        }
        break;
    }
    default: break;
    }
    if (target != nullptr)
        setCurrentAppButton(target, true);
}

bool MainWindow::handleAppKey(AppButton *button, QKeyEvent *event)
{
    const QString pkgId = button->property(Defs::KEY_GET_PACKAGES.toUtf8()).toString();
    const QString label = button->property(Defs::KEY_GET_LABEL.toUtf8()).toString();
    const QString deviceId = button->property("deviceId").toString();
    const Qt::KeyboardModifiers mods = event->modifiers() & ~Qt::KeypadModifier;
    switch (event->key()) {
    case Qt::Key_Left: case Qt::Key_Right: case Qt::Key_Up: case Qt::Key_Down:
    case Qt::Key_Home: case Qt::Key_End:
        if (mods != Qt::NoModifier)
            return false;
        moveAppFocus(button, event->key());
        return true;
    case Qt::Key_Return: case Qt::Key_Enter:
        launchApp(deviceId, pkgId, label, mods == Qt::ShiftModifier);
        return true;
    case Qt::Key_Menu:
        showAppContextMenu(button, button->mapToGlobal(button->rect().center()));
        return true;
    case Qt::Key_F10:
        if (mods == Qt::ShiftModifier) {
            showAppContextMenu(button, button->mapToGlobal(button->rect().center()));
            return true;
        }
        return false;
    default:
        break;
    }
    if (event->matches(QKeySequence::Copy)) {
        copyAppLink(deviceId, pkgId);
        return true;
    }
    // Typing a letter jumps to the search field and starts the search.
    if ((mods == Qt::NoModifier || mods == Qt::ShiftModifier) && !event->text().isEmpty()
        && event->text().at(0).isPrint() && !event->text().at(0).isSpace() && searchEdit->isVisible() && searchEdit->isEnabled()) {
        searchEdit->setFocus(Qt::OtherFocusReason);
        searchEdit->insert(event->text());
        return true;
    }
    return false;
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::KeyPress) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (watched == searchEdit) {
            if (key->key() == Qt::Key_Down && key->modifiers() == Qt::NoModifier) {
                const QList<AppButton *> list = visibleAppButtons();
                if (!list.isEmpty()) {
                    setCurrentAppButton(currentApp ? currentApp.data() : list.first(), true);
                    return true;
                }
            }
        } else if (AppButton *button = dynamic_cast<AppButton *>(watched)) {
            if (handleAppKey(button, key))
                return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape && event->modifiers() == Qt::NoModifier) {
        if (!searchEdit->text().isEmpty()) {
            searchEdit->clear();
            applyFilter();
            searchEdit->setFocus();
        } else if (dynamic_cast<AppButton *>(focusWidget()) != nullptr && searchEdit->isVisible() && searchEdit->isEnabled()) {
            searchEdit->setFocus();
        } else {
            close();  // to the tray; the app keeps running
        }
        event->accept();
        return;
    }
    QMainWindow::keyPressEvent(event);
}
