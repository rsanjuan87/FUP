#ifndef APPLICATION_H
#define APPLICATION_H

#include <functional>
#include <QSingleApp/SingleApplication>
#include <QElapsedTimer>
#include <QUrl>


class Application : public SingleApplication
{
    Q_OBJECT
public:
    Application( int &argc, char *argv[],
                 bool allowSecondary = false,
                 Options options = Mode::User,
                 int timeout = 1000 );

    // Parses fup://launch?device=<id>&pkg=<package>. Returns false (and touches nothing)
    // for any other scheme/host/shape. The package id is validated by the caller.
    static bool parseLaunchUrl(const QUrl &url, QString *deviceId, QString *pkgId);

    // Parses fup://home?device=<id>. Same validation of the device id as parseLaunchUrl.
    static bool parseHomeUrl(const QUrl &url, QString *deviceId);

    // Rate-limited entry point shared by every platform: validates the URL with parseLaunchUrl
    // (or parseHomeUrl) and emits launchRequested (or homeRequested). Returns true when the request was accepted.
    bool handleLaunchUrl(const QUrl &url);
    // Command-line / single-instance message path (Linux and Windows deliver the URL as an
    // argument). Anything that is not a valid fup://launch URL is ignored.
    bool handleLaunchMessage(const QByteArray &message);
    // True for fup://notify (no parameters): the notifier apps use it to tell the running FUP
    // that responses are waiting in the inbox folder. Nothing in the URL is trusted or read.
    static bool isNotifyUrl(const QUrl &url);
    // Called once the window can take install requests: files opened before that (Finder "Open With"
    // starting FUP cold) are delivered now, after the phones had time to be listed.
    void setInstallReady();
    // Message a second launch sends to the running instance: "show the main window".
    static QByteArray showMessage() { return QByteArrayLiteral("show"); }
    // Message that asks the running instance to install files: "install\n<path>\n<path>...".
    static QByteArray installMessage(const QStringList &paths);
    // Existing .apk / .aab paths among command line arguments (relative ones are made absolute).
    static QStringList installPaths(const QStringList &arguments);

    /// Asked before FUP quits through the OS (Cmd+Q, Dock); return false to cancel the quit.
    std::function<bool()> quitGuard;

private:
public:
    /// True while an install request is being handled (or arrived a moment ago): the main window must
    /// stay hidden then, only the dialogs of the install show.
    bool installInProgress() const;
    /// A request (argument, message, Open With) just arrived; used to ignore the activation it causes.
    void noteInstallRequest();
private:
    QElapsedTimer lastInstallRequest;
    bool installReady = false;
    QStringList earlyInstalls;
    void deliverInstall(const QStringList &paths);
    QElapsedTimer lastLaunchRequest;
    QElapsedTimer lastHomeRequest;

signals:
    // Emitted when the OS opens a fup:// URL (native launcher click).
    void launchRequested(QString deviceId, QString pkgId);
    // Emitted when the OS opens fup://home?device=<id> (Home launcher click). Never asks for confirmation.
    void homeRequested(QString deviceId);
    // A second launch asked the running instance to show its main window.
    void showRequested();
    // Files to install on a phone (right-click menu of the file manager, "Open with", command line).
    void installRequested(QStringList paths);
    // fup://notify arrived: read the responses of the notifier apps.
    void notifierResponses();

#ifdef Q_OS_MACOS
public:
    bool eventFilter(QObject *watched, QEvent *event) override;
    bool event(QEvent *event) override;
protected:
    Qt::ApplicationState _prevAppState;
signals:
    void clickedOnDock();
#endif
};

#endif // APPLICATION_H
