#include "application.h"
#include <QApplicationStateChangeEvent>
#include <QDebug>
#include <QFileInfo>
#include <QTimer>
#include <QFileOpenEvent>
#include <QUrlQuery>
#include "Defs.h"

Application::Application(int &argc, char *argv[], bool allowSecondary, Options options, int timeout)
    :SingleApplication(argc, argv, allowSecondary, options, timeout)
{
#ifdef Q_OS_MACOS
    installEventFilter(this);
#endif // Q_OS_MACOS
}

bool Application::parseLaunchUrl(const QUrl &url, QString *deviceId, QString *pkgId)
{
    if (!url.isValid() || url.scheme().compare(Defs::UrlScheme, Qt::CaseInsensitive) != 0
        || url.host().compare(Defs::UrlHostLaunch, Qt::CaseInsensitive) != 0)
        return false;
    const QUrlQuery query(url);
    const QString device = query.queryItemValue("device", QUrl::FullyDecoded);
    const QString pkg = query.queryItemValue("pkg", QUrl::FullyDecoded);
    if (device.isEmpty() || pkg.isEmpty() || device.size() > 256 || pkg.size() > 256)
        return false;
    // Control characters have no place in a serial or a package name.
    for (const QString &value : {device, pkg}) {
        for (const QChar c : value) {
            if (c.unicode() < 0x20 || c.unicode() == 0x7f)
                return false;
        }
    }
    *deviceId = device;
    *pkgId = pkg;
    return true;
}

bool Application::parseHomeUrl(const QUrl &url, QString *deviceId)
{
    if (!url.isValid() || url.scheme().compare(Defs::UrlScheme, Qt::CaseInsensitive) != 0
        || url.host().compare(Defs::UrlHostHome, Qt::CaseInsensitive) != 0)
        return false;
    const QString device = QUrlQuery(url).queryItemValue("device", QUrl::FullyDecoded);
    if (device.isEmpty() || device.size() > 256)
        return false;
    for (const QChar c : device) {
        if (c.unicode() < 0x20 || c.unicode() == 0x7f)
            return false;
    }
    *deviceId = device;
    return true;
}

bool Application::isNotifyUrl(const QUrl &url)
{
    return url.isValid() && url.scheme().compare(Defs::UrlScheme, Qt::CaseInsensitive) == 0
           && url.host().compare(Defs::UrlHostNotify, Qt::CaseInsensitive) == 0
           && !url.hasQuery();
}

bool Application::handleLaunchUrl(const QUrl &url)
{
    QString deviceId, pkgId;
    if (isNotifyUrl(url)) {
        emit notifierResponses();
        return true;
    }
    if (parseHomeUrl(url, &deviceId)) {
        if (lastHomeRequest.isValid() && lastHomeRequest.elapsed() < 1000) {
            qWarning() << "fup:// home ignored: too many requests";
            return false;
        }
        lastHomeRequest.start();
        emit homeRequested(deviceId);
        return true;
    }
    if (!parseLaunchUrl(url, &deviceId, &pkgId)) {
        qWarning() << "ignoring unsupported open request" << url.scheme();
        return false;
    }
    // Rate limit: a page or script that fires links in a loop cannot flood the phone.
    if (lastLaunchRequest.isValid() && lastLaunchRequest.elapsed() < 2000) {
        qWarning() << "fup:// launch ignored: too many requests";
        return false;
    }
    lastLaunchRequest.start();
    emit launchRequested(deviceId, pkgId);
    return true;
}

bool Application::installInProgress() const
{
    return lastInstallRequest.isValid() && lastInstallRequest.elapsed() < 20000;
}

void Application::noteInstallRequest()
{
    lastInstallRequest.restart();
}

void Application::deliverInstall(const QStringList &paths)
{
    if (paths.isEmpty())
        return;
    noteInstallRequest();
    if (!installReady) {
        for (const QString &path : paths) {
            if (!earlyInstalls.contains(path))
                earlyInstalls << path;
        }
        return;
    }
    emit installRequested(paths);
}

void Application::setInstallReady()
{
    installReady = true;
    if (earlyInstalls.isEmpty())
        return;
    const QStringList paths = earlyInstalls;
    earlyInstalls.clear();
    // The phone list is empty right after a cold start: give adb a moment before asking which phone.
    QTimer::singleShot(6000, this, [this, paths]() { emit installRequested(paths); });   // then waits for known phones
}

QByteArray Application::installMessage(const QStringList &paths)
{
    return QByteArrayLiteral("install\n") + paths.join(QLatin1Char('\n')).toUtf8();
}

QStringList Application::installPaths(const QStringList &arguments)
{
    QStringList out;
    for (const QString &argument : arguments) {
        if (argument.startsWith(QLatin1Char('-')) || argument.contains(QStringLiteral("://")))
            continue;
        const QFileInfo info(argument);
        const QString suffix = info.suffix().toLower();
        if ((suffix == QLatin1String("apk") || suffix == QLatin1String("aab")) && info.isFile()) {
            const QString absolute = info.absoluteFilePath();
            if (!out.contains(absolute))
                out << absolute;
        }
    }
    return out;
}

bool Application::handleLaunchMessage(const QByteArray &message)
{
    // Install request: a list of paths, one per line. Only existing .apk / .aab files go on.
    if (message.startsWith("install\n")) {
        if (message.size() > 64 * 1024)
            return false;
        const QStringList paths = installPaths(QString::fromUtf8(message.mid(8)).split(QLatin1Char('\n'), Qt::SkipEmptyParts));
        if (paths.isEmpty())
            return false;
        deliverInstall(paths.mid(0, 50));
        return true;
    }
    // A launch URL is short; anything bigger is not one.
    if (message.size() > 2048)
        return false;
    const QString text = QString::fromUtf8(message).trimmed();
    if (text == QLatin1String("show")) {
        emit showRequested();
        return true;
    }
    if (!text.startsWith(Defs::UrlScheme + QStringLiteral("://"), Qt::CaseInsensitive))
        return false;
    return handleLaunchUrl(QUrl(text, QUrl::StrictMode));
}

#ifdef Q_OS_MACOS
bool Application::event(QEvent *event)
{
    if (event->type() == QEvent::FileOpen) {
        auto *open = static_cast<QFileOpenEvent *>(event);
        // A file (Finder "Open With", drop on the icon): .apk and .aab are installed, a URL is a launcher.
        if (!open->file().isEmpty()) {
            const QStringList paths = installPaths({open->file()});
            deliverInstall(paths);
            return true;
        }
        handleLaunchUrl(open->url());
        return true;
    }
    if (event->type() == QEvent::Quit && quitGuard && !quitGuard()) {
        event->ignore();
        return true;
    }
    return SingleApplication::event(event);
}

bool Application::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == this && event->type() == QEvent::ApplicationStateChange) {
        auto ev = static_cast<QApplicationStateChangeEvent*>(event);
        if (_prevAppState == Qt::ApplicationActive
                && ev->applicationState() == Qt::ApplicationActive) {
            emit clickedOnDock();
        }
        _prevAppState = ev->applicationState();
    }
    return SingleApplication::eventFilter(watched, event);
}
#endif // Q_OS_MACOS
