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
#include "modal_guard.h"
#include "startup_splash.h"
#include "native_dialogs.h"
#include <cstdio>
#include "server.h"

#include <QApplication>
#include <QStyleFactory>
#include <QSystemTrayIcon>
#include <QMenu>
#include <QTimer>
#include <QTranslator>
#include <QLibraryInfo>
#include <QDir>
#include <QLocale>
#include <QMessageBox>
#include <thread>
#include "Defs.h"
#include "onboarding_dialog.h"
#include "tools_manager.h"
#include "platform_style.h"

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
    // Device icons and pixmaps are drawn at the device pixel ratio (must be set before the app exists).
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);

    HttpServer server;
    // qputenv("QT_QPA_PLATFORM_PLUGIN_PATH", QString(QFileInfo(argv[0]).dir().path()+"/Plugins").toUtf8());
    // One FUP per user, whichever copy of the app was started: the key of the single-instance layer
    // must not depend on the path of the executable (dist/, a build folder, /Applications, an
    // AppImage mount...), or a right-click entry, a launcher or the autostart that holds another
    // path would start a second FUP that fights the first one for the ports.
    // FUP_INSTANCE_ID gives a test run its own instance (and its own settings): QA only.
    const QByteArray instanceId = qgetenv("FUP_INSTANCE_ID");
    if (!instanceId.isEmpty())
        QCoreApplication::setApplicationName(QStringLiteral("FUP-") + QString::fromLatin1(instanceId.left(32)));
    Application app(argc, argv, true,
                    Application::Mode::User | Application::Mode::ExcludeAppPath);
    // Keep in sync with VERSION in app/FUP.pro.
    QCoreApplication::setApplicationVersion(QStringLiteral("1.1.0"));
#ifdef Q_OS_MACOS
    if (QStyle *nativeStyle = QStyleFactory::create(QStringLiteral("macintosh")))
        app.setStyle(nativeStyle);
#endif
    const QStringList argl = app.arguments();
    bool backgroundStart = false;
    for (int i = 1; i < argl.size(); ++i) {
        if (argl.at(i) == QLatin1String("--background"))
            backgroundStart = true;
    }

    // Linux/Windows: the OS starts a second FUP with the fup:// URL as an argument. Hand it to
    // the running instance and exit; the URL is validated by the primary, not here.
    QList<QByteArray> launchUrls;
    for (int i = 1; i < argl.size(); ++i) {
        if (argl.at(i).startsWith(Defs::UrlScheme + QStringLiteral("://"), Qt::CaseInsensitive))
            launchUrls.append(argl.at(i).toUtf8());
    }
    const QStringList installFiles = Application::installPaths(argl.mid(1));
    if (app.isSecondary()) {
        // A second launch (autostart, direct exec, Linux/Windows launcher) never starts a second
        // instance: no ports, no tray icon, no config access. It asks the running one to show
        // its window, or hands it the fup:// URL, and exits.
        const QByteArray message = !installFiles.isEmpty() ? Application::installMessage(installFiles)
                                   : launchUrls.isEmpty() ? Application::showMessage()
                                                          : launchUrls.first();
        // One message per launch: the receiving socket may merge back-to-back messages.
        const bool sent = app.sendMessage(message, 1000);
        if (!sent)
            fprintf(stderr, "FUP is already running but did not answer. Close it and start FUP again.\n");
        return sent ? 0 : 1;
    }

    platform_style::install(app); // Windows/Linux native look; no-op on macOS
    ModalGuard::instance().install();   // modal dialogs always come to the front

    // Qt6: Many types are auto-registered, but we keep these for custom types
    qRegisterMetaType<QList<LauncherInfo*>>();
    qRegisterMetaType<QSet<LauncherInfo*>>();

    // Qt's own strings (standard buttons, file dialogs) come from qtbase_<lang>.qm. Look in the bundle first
    // (FUP.app/Contents/Resources/translations), then next to the executable, then the Qt install; when no file
    // exists nothing is installed and the explicit button texts set in the dialogs still apply.
    QTranslator qtTranslator;
    const QStringList qtDirs = {QCoreApplication::applicationDirPath() + QStringLiteral("/../Resources/translations"),
                                QCoreApplication::applicationDirPath() + QStringLiteral("/translations"),
                                QLibraryInfo::location(QLibraryInfo::TranslationsPath)};
    for (const QString &dir : qtDirs) {
        if (QDir(dir).exists()
            && qtTranslator.load(QLocale(), QStringLiteral("qtbase"), QStringLiteral("_"), dir)) {
            app.installTranslator(&qtTranslator);
            break;
        }
    }

    // Translations are embedded (embed_translations): fup_<lang>.qm under :/i18n.
    QTranslator translator;
    if (translator.load(QLocale(), QStringLiteral("fup"), QStringLiteral("_"), QStringLiteral(":/i18n")))
        app.installTranslator(&translator);

    // Cold start: a small card tells the user FUP is on its way (the window and the phone list take a
    // few seconds). Not for a hidden start (autostart, --background): that must stay invisible.
    StartupSplash *splash = nullptr;
    if (!backgroundStart && installFiles.isEmpty() && qEnvironmentVariableIsEmpty("FUP_NO_SPLASH")) {
        splash = new StartupSplash;
        splash->present();
    }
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
    if (splash != nullptr)
        splash->setStatus(QObject::tr("Loading the window...", "splash.window"));
    w = new MainWindow (&tray, &menu, &server);
    if (splash != nullptr)
        splash->setStatus(QObject::tr("Looking for devices...", "splash.phones"));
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
    // A second launch (or the activation Finder causes with "Open With") shows the control center, except
    // when it carries files to install: then only the dialogs of the install appear. The message arrives
    // just after the signal, hence the short wait.
    const auto showUnlessInstalling = [&app]() {
        QTimer::singleShot(600, w, [&app]() {
            if (w != nullptr && !app.installInProgress())
                w->showControlCenter();
        });
    };
    QObject::connect(&app, &SingleApplication::instanceStarted, w, showUnlessInstalling);
    QObject::connect(&app, &Application::launchRequested, w, &MainWindow::handleLaunchRequest);
    QObject::connect(&app, &Application::homeRequested, w, &MainWindow::openHome);
    QObject::connect(&app, &Application::installRequested, w,
                     [](const QStringList &paths) { if (w != nullptr) w->installFilesWhenSettled(paths); });
    app.setInstallReady();
    QObject::connect(&app, &Application::notifierResponses, w, &MainWindow::drainNotifierInbox);
    QObject::connect(&app, &Application::showRequested, w, []() {
        if (w != nullptr)
            w->showControlCenter();
    });
    QObject::connect(&app, SIGNAL(receivedMessage(quint32, QByteArray)), w, SLOT(parceReceivedMessage(quint32, QByteArray)));

#ifdef Q_OS_MACOS
    QObject::connect(&app, &Application::clickedOnDock, w, showUnlessInstalling);
#endif
    // Cold start shows the control center (device list) unless FUP was started in the background
    // or a fup:// launcher URL asked for an app / Home: those must never show the control center.
    QTimer coldShow;
    if (!backgroundStart && launchUrls.isEmpty() && installFiles.isEmpty()) {
        coldShow.setSingleShot(true);
        coldShow.setInterval(350);
        QObject::connect(&coldShow, &QTimer::timeout, w, []() {
            if (w != nullptr && !w->isVisible())
                w->showControlCenter();
        });
        QObject::connect(&app, &Application::launchRequested, &coldShow,
                         [&coldShow]() { coldShow.stop(); });
        QObject::connect(&app, &Application::homeRequested, &coldShow,
                         [&coldShow]() { coldShow.stop(); });
        coldShow.start();
    }
    // Cold start with .apk / .aab arguments: install once the phones had time to be listed.
    if (!installFiles.isEmpty()) {
        app.noteInstallRequest();
        QTimer::singleShot(6000, w, [installFiles]() { if (w != nullptr) w->installFilesWhenSettled(installFiles); });
    }
    // Cold start through a fup:// URL: the main window keeps the request until the device and
    // its launcher list are known (see MainWindow::handleLaunchRequest).
    for (const QByteArray &url : qAsConst(launchUrls))
        w->parceReceivedMessage(0, url);

    // Tools: the wizard shows on the first run, or when a tool FUP can download is missing.
    // The update check runs in the background and never blocks the UI.
    QTimer::singleShot(800, w, []() {
        if (w == nullptr)
            return;
        if (OnboardingDialog::shouldShow()) {
            OnboardingDialog wizard(w);
            wizard.exec();
        }
    });
    ToolsManager &tools = ToolsManager::instance();
    QObject::connect(&tools, &ToolsManager::updateAvailable, w,
                     [&tray](const QString &, const QStringList &) {
        tray.showMessage(QObject::tr("FUP tools update", "tools.update_title"),
                         QObject::tr("A newer set of tools is available. Open Settings > Check tools to update.",
                                     "tools.update_message"),
                         QSystemTrayIcon::Information, 10000);
    });
    tools.startupCheck();
    // The splash goes once the window (or the tray) is up and the phones had a moment to be listed.
    if (splash != nullptr)
        splash->finishSoon(1800);

    if (!server.start()) {
        native_dialogs::warning(w, "FUP",
                             "Could not listen on port " + QString::number(Defs::serverPort) +
                                 ": " + server.errorString() +
                                 "\nNotifications and apps from the phone will not arrive. "
                                 "Close the other program using the port and restart FUP.");
    }


    return app.exec();
}
