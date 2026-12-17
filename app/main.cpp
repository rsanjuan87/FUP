// #include "mainwindow.h"

// #include <QApplication>
// #include <QSystemTrayIcon>
// #include <QMenu>

// #include "models/launcherinfo.h"

// int main(int argc, char *argv[])
// {
//     QIcon::setFallbackSearchPaths(QIcon::fallbackSearchPaths() << ":/imgs/elementary_icons");
//     qRegisterMetaType<QList<LauncherInfo*>>("QList<LauncherInfo*>");
//     qRegisterMetaType<QSet<LauncherInfo*>>("QSet<LauncherInfo*>");
//     qRegisterMetaType<QProcess::ExitStatus>("QProcess::ExitStatus");

//     QApplication a(argc, argv);
//     QSystemTrayIcon tray;
//     tray.setIcon(QIcon(":tray_light"));
//     tray.show();
// #ifdef Q_OS_MAC
//     qApp->setWindowIcon(QIcon(":/imgs/icon_mac"));
// #else
//     qApp->setWindowIcon(QIcon(":/imgs/icon"));
// #endif

//     QMenu menu;
//     tray.setContextMenu(&menu);
//     MainWindow w(&tray, &menu);
//     w.show();
//     a.setQuitOnLastWindowClosed(false);
//     return a.exec();
// }

#include "mainwindow.h"
#include "application.h"
#include <cstdio>
#include "server.h"

#include <QApplication>
#include <QSystemTrayIcon>
#include <QMenu>
#include <QTimer>
#include <QTranslator>
#include <QLocale>
#include <QMessageBox>
#include <thread>
#include "Defs.h"

MainWindow* w = nullptr;

#ifdef Q_OS_MAC
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/usb/IOUSBLib.h>
#include <IOKit/IOMessage.h>

bool init = false;

void DeviceAdded(void* refCon, io_iterator_t iterator) {
    io_service_t service;
    while ((service = IOIteratorNext(iterator))) {
        CFStringRef deviceName = (CFStringRef) IORegistryEntryCreateCFProperty(service, CFSTR(kUSBProductString), kCFAllocatorDefault, 0);
        if (deviceName) {
            char deviceNameCString[256];
            CFStringGetCString(deviceName, deviceNameCString, 256, kCFStringEncodingUTF8);
            // qDebug() << "Device connected: " << deviceNameCString;
            if(init){
                w->requestLoadDevices();
            }else{
                init = true;
            }
            CFRelease(deviceName);
        }
        IOObjectRelease(service);
    }
}

void startDeviceMonitor() {
    mach_port_t masterPort;
    IOMasterPort(MACH_PORT_NULL, &masterPort);

    CFMutableDictionaryRef matchingDict = IOServiceMatching(kIOUSBDeviceClassName);
    if (!matchingDict) {
        qCritical() << "Failed to create matching dictionary.";
        return;
    }

    io_iterator_t addedIter;
    IONotificationPortRef notifyPort = IONotificationPortCreate(masterPort);
    CFRunLoopSourceRef runLoopSource = IONotificationPortGetRunLoopSource(notifyPort);

    CFRunLoopAddSource(CFRunLoopGetCurrent(), runLoopSource, kCFRunLoopDefaultMode);

    kern_return_t kr = IOServiceAddMatchingNotification(notifyPort,
                                                        kIOFirstMatchNotification,
                                                        matchingDict,
                                                        DeviceAdded,
                                                        nullptr,
                                                        &addedIter);

    if (kr != KERN_SUCCESS) {
        qCritical() << "Failed to add matching notification.";
        return;
    }

    // Call the callback once for devices that are already connected
    DeviceAdded(nullptr, addedIter);

    // Start the run loop to keep the program running
    CFRunLoopRun();
}

#elif defined(Q_OS_WIN)
#include <windows.h>
#include <dbt.h>

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_DEVICECHANGE:
        if (wParam == DBT_DEVICEARRIVAL) {
            qDebug() << "New device connected!";
            w->requestLoadDevices();
        }
        break;
    default:
        return DefWindowProc(hwnd, msg, wParam, lParam);
    }
    return 0;
}

void startDeviceMonitor() {
    HINSTANCE hInstance = GetModuleHandle(NULL);
    WNDCLASSEX wc = { sizeof(WNDCLASSEX), CS_CLASSDC, WndProc, 0L, 0L, GetModuleHandle(NULL), NULL, NULL, NULL, NULL, "Sample Window Class", NULL };
    RegisterClassEx(&wc);

    HWND hwnd = CreateWindow(wc.lpszClassName, "Device Notification Window", WS_OVERLAPPEDWINDOW, 100, 100, 300, 300, NULL, NULL, wc.hInstance, NULL);

    // Register for device notifications
    DEV_BROADCAST_DEVICEINTERFACE notificationFilter;
    ZeroMemory(&notificationFilter, sizeof(notificationFilter));
    notificationFilter.dbcc_size = sizeof(DEV_BROADCAST_DEVICEINTERFACE);
    notificationFilter.dbcc_devicetype = DBT_DEVTYP_DEVICEINTERFACE;

    HDEVNOTIFY hDevNotify = RegisterDeviceNotification(hwnd, &notificationFilter, DEVICE_NOTIFY_WINDOW_HANDLE);

    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    UnregisterDeviceNotification(hDevNotify);
}

#elif defined(Q_OS_LINUX)
// No udev rule is written here (that needs root). Devices are loaded at startup and on demand.
void startDeviceMonitor() {
    qDebug() << "USB hotplug monitor is not available on Linux; use the refresh action.";
}

#endif

int main(int argc, char *argv[]) {

    HttpServer server;
    // qputenv("QT_QPA_PLATFORM_PLUGIN_PATH", QString(QFileInfo(argv[0]).dir().path()+"/Plugins").toUtf8());
    Application app(argc, argv, true);
    const QStringList argl = app.arguments();

    // Linux/Windows: the OS starts a second FUP with the fup:// URL as an argument. Hand it to
    // the running instance and exit; the URL is validated by the primary, not here.
    QList<QByteArray> launchUrls;
    for (int i = 1; i < argl.size(); ++i) {
        if (argl.at(i).startsWith(Defs::UrlScheme + QStringLiteral("://"), Qt::CaseInsensitive))
            launchUrls.append(argl.at(i).toUtf8());
    }
    if (app.isSecondary()) {
        // A second launch (autostart, direct exec, Linux/Windows launcher) never starts a second
        // instance: no ports, no tray icon, no config access. It asks the running one to show
        // its window, or hands it the fup:// URL, and exits.
        const QByteArray message = launchUrls.isEmpty() ? Application::showMessage()
                                                        : launchUrls.first();
        // One message per launch: the receiving socket may merge back-to-back messages.
        const bool sent = app.sendMessage(message, 1000);
        if (!sent)
            fprintf(stderr, "FUP is already running but did not answer. Close it and start FUP again.\n");
        return sent ? 0 : 1;
    }

    // Qt6: Many types are auto-registered, but we keep these for custom types
    qRegisterMetaType<QList<LauncherInfo*>>();
    qRegisterMetaType<QSet<LauncherInfo*>>();

    // Translations are embedded (embed_translations): fup_<lang>.qm under :/i18n.
    QTranslator translator;
    if (translator.load(QLocale(), QStringLiteral("fup"), QStringLiteral("_"), QStringLiteral(":/i18n")))
        app.installTranslator(&translator);

    QSystemTrayIcon tray;
    tray.setIcon(QIcon(":tray_light"));
    tray.show();
#ifdef Q_OS_MAC
    qApp->setWindowIcon(QIcon(":/imgs/icon_mac"));
#else
    qApp->setWindowIcon(QIcon(":/imgs/icon"));
#endif

    QMenu menu;
    tray.setContextMenu(&menu);
    w = new MainWindow (&tray, &menu, &server);
    w->show();
    app.setQuitOnLastWindowClosed(false);

    QTimer::singleShot(5000, []{
#ifdef Q_OS_MAC
        std::thread monitorThread(startDeviceMonitor);
        monitorThread.detach();
#elif defined(Q_OS_WIN)
        std::thread monitorThread(startDeviceMonitor);
        monitorThread.detach();
#elif defined(Q_OS_LINUX)
        startDeviceMonitor();
#endif
    });

    app.quitGuard = []() { return w == nullptr || w->confirmQuit(); };
    QObject::connect(&app, SIGNAL(instanceStarted()), w, SLOT(show()));
    QObject::connect(&app, &Application::launchRequested, w, &MainWindow::handleLaunchRequest);
    QObject::connect(&app, &Application::showRequested, w, []() {
        if (w == nullptr)
            return;
        w->setWindowState((w->windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
        w->show();
        w->raise();
        w->activateWindow();
    });
    QObject::connect(&app, SIGNAL(receivedMessage(quint32, QByteArray)), w, SLOT(parceReceivedMessage(quint32, QByteArray)));

#ifdef Q_OS_MACOS
    QObject::connect(&app, SIGNAL(clickedOnDock()), w, SLOT(show()));
#endif
    // Cold start through a fup:// URL: the main window keeps the request until the device and
    // its launcher list are known (see MainWindow::handleLaunchRequest).
    for (const QByteArray &url : qAsConst(launchUrls))
        w->parceReceivedMessage(0, url);

    if (!server.start()) {
        QMessageBox::warning(w, "FUP",
                             "Could not listen on port " + QString::number(Defs::serverPort) +
                                 ": " + server.errorString() +
                                 "\nNotifications and apps from the phone will not arrive. "
                                 "Close the other program using the port and restart FUP.");
    }


    return app.exec();
}
