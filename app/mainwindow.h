#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QDebug>
#include <QMainWindow>
#include <QMouseEvent>
#include <QProcess>
#include <QPushButton>
#include <QThread>
#include <QVBoxLayout>
#include <QSystemTrayIcon>
#include <QElapsedTimer>
#include <memory>

#include "Device.h"
#include "WrapLayout.h"
#include "config.h"
#include "devicesmanager.h"
#include "server.h"
#include "native_launcher_writer.h"
#include "notification_popup.h"
#include "call_popup.h"
#include "device_status_widget.h"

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
    void launchApp(const QString &deviceId, const QString &pkgId, const QString &label);
public slots:
    // fup://launch request from a native launcher: selects the device, looks the app up
    // in its launcher list and starts it. Unknown device or package is ignored (qWarning).
    void handleLaunchRequest(QString deviceId, QString pkgId);
    /// Before quitting: asks what to do with the scrcpy windows still open. False cancels the quit.
    bool confirmQuit();
    void createNativeLaunchers();
    void removeNativeLaunchers();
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
protected slots:
    // void loadDeviceslist(QStringList);
    void connectCurrentDevice();
    void requestAction(QString action, std::function<void (QProcess *)> onAdbFinished = nullptr);
    void requestAction(QString action, QMap<QString, QString> extras, std::function<void (QProcess *)> onAdbFinished = nullptr);
    void init();
    //void updatePackages(QStringList list);


    void onAppClick(QWidget *w);
    void on_devices_currentIndexChanged(int index);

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

    void on_actionNotifications_triggered(bool checked);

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
    DevicesManager* devicesManager;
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
    void showTrayInfo(const QString &text);

signals:
    void deviceDisconected(QString);
    void reloadDevices();
};




#endif // MAINWINDOW_H
