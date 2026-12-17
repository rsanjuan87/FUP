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

    // Rate-limited entry point shared by every platform: validates the URL with parseLaunchUrl
    // and emits launchRequested. Returns true when the request was accepted.
    bool handleLaunchUrl(const QUrl &url);
    // Command-line / single-instance message path (Linux and Windows deliver the URL as an
    // argument). Anything that is not a valid fup://launch URL is ignored.
    bool handleLaunchMessage(const QByteArray &message);
    // Message a second launch sends to the running instance: "show the main window".
    static QByteArray showMessage() { return QByteArrayLiteral("show"); }

    /// Asked before FUP quits through the OS (Cmd+Q, Dock); return false to cancel the quit.
    std::function<bool()> quitGuard;

private:
    QElapsedTimer lastLaunchRequest;

signals:
    // Emitted when the OS opens a fup:// URL (native launcher click).
    void launchRequested(QString deviceId, QString pkgId);
    // A second launch asked the running instance to show its main window.
    void showRequested();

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
