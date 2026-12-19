#ifndef ONBOARDING_DIALOG_H
#define ONBOARDING_DIALOG_H

#include "tools_manager.h"

#include <QProcess>
#include <QTimer>
#include <QWizard>
#include <QWizardPage>
#include <functional>

class QCheckBox;
class QLabel;
class QListWidget;
class QProgressBar;
class QPushButton;

/// First-run wizard: Welcome -> Tools (download adb and scrcpy) -> Phone (USB debugging) -> Done.
/// Also opened from Settings and from the tray ("Check tools...") on the Tools page.
class OnboardingDialog : public QWizard
{
    Q_OBJECT
public:
    enum PageId { WelcomePageId, ToolsPageId, NotificationsPageId, FileMenuPageId, PhonePageId, DonePageId };

    explicit OnboardingDialog(QWidget *parent = nullptr, PageId start = WelcomePageId);

    /// True on the first run, or when a tool FUP can download is missing or does not match.
    static bool shouldShow();
    /// Opens the wizard on the Tools page (modal) and returns the dialog result.
    static int runToolsCheck(QWidget *parent);

    /// Asks the system for the notification permission and reports the answer. Set by the main
    /// window on macOS; when empty the Notifications page is skipped.
    using PermissionRequester = std::function<void(std::function<void(bool)>)>;
    static void setNotificationRequester(PermissionRequester requester);
    static PermissionRequester notificationRequester();

protected:
    void done(int result) override;
    int nextId() const override;
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void hideRulers();
    /// Alert look: the window is as tall as the page in view, with no empty space under it.
    void fitToPage();
    bool alertLook = false;   ///< macOS + "System" dialog style: the look of a system alert
    class MacMaterial *material = nullptr;
};

class WelcomePage : public QWizardPage
{
    Q_OBJECT
public:
    explicit WelcomePage(QWidget *parent = nullptr);
};

class ToolsPage : public QWizardPage
{
    Q_OBJECT
public:
    explicit ToolsPage(QWidget *parent = nullptr);
    void initializePage() override;

private slots:
    void refresh();
    void onInstallStarted(ToolsManager::Tool tool);
    void onInstallStage(ToolsManager::Tool tool, const QString &stage);
    void onInstallProgress(ToolsManager::Tool tool, qint64 received, qint64 total);
    void onInstallFinished(ToolsManager::Tool tool, bool ok, const QString &error);
    void onUpdateAvailable(const QString &release, const QStringList &tools);
    void onUpdateCheckFinished(bool ok, const QString &error);
    void primaryClicked(int tool);
    void secondaryClicked(int tool);

private:
    struct Row {
        QLabel *name = nullptr;
        QLabel *state = nullptr;
        QLabel *detail = nullptr;
        QProgressBar *bar = nullptr;
        QPushButton *primary = nullptr;
        QPushButton *secondary = nullptr;
        QString error;
        QString stage;
        bool installing = false;
    };
    Row rows_[ToolsManager::kToolCount];
    QPushButton *downloadAll_ = nullptr;
    QPushButton *checkNow_ = nullptr;
    QPushButton *applyUpdate_ = nullptr;
    QLabel *banner_ = nullptr;
    QLabel *summary_ = nullptr;
    QCheckBox *autoCheck_ = nullptr;
};

class PhonePage : public QWizardPage
{
    Q_OBJECT
public:
    explicit PhonePage(QWidget *parent = nullptr);
    void initializePage() override;
    void cleanupPage() override;
    bool validatePage() override;

private slots:
    void poll();
    void onPollFinished();

private:
    void stopPolling();
    QListWidget *devices_ = nullptr;
    QLabel *hint_ = nullptr;
    QProcess adb_;
    QTimer timer_;
};

/// One permission, one page: the system notification permission.
class NotificationsPage : public QWizardPage
{
    Q_OBJECT
public:
    explicit NotificationsPage(QWidget *parent = nullptr);

private:
    QLabel *status_ = nullptr;
    QPushButton *allow_ = nullptr;
};

/// One permission, one page: the "Install on Android with FUP" entry of the file manager's right-click
/// menu. Only shown where such an entry exists (FileIntegration::isSupported()).
class FileMenuPage : public QWizardPage
{
    Q_OBJECT
public:
    explicit FileMenuPage(QWidget *parent = nullptr);
    void initializePage() override;

private:
    void refresh();
    QLabel *status_ = nullptr;
    QPushButton *allow_ = nullptr;
    QPushButton *open_ = nullptr;
};

class DonePage : public QWizardPage
{
    Q_OBJECT
public:
    explicit DonePage(QWidget *parent = nullptr);
    void initializePage() override;

private:
    QLabel *text_ = nullptr;
};

#endif // ONBOARDING_DIALOG_H
