#ifndef CONFIGDIALOG_H
#define CONFIGDIALOG_H

#include "config.h"

#include <QDialog>
#include <functional>

class QCheckBox;
class QComboBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class PreferencesTabWidget;
class QVBoxLayout;
class QWidget;

/// Global settings of FUP: what applies to every phone. A phone can override most of the window,
/// video, notification and connection options in the control center ("Same as global settings").
///
/// Four pages, from what everybody touches to what almost nobody does:
///   General        phones and tools (Wi-Fi link, update check)
///   Notifications  popups, one-time codes, calls
///   Windows        how phone apps open on the computer
///   Advanced       paths of the tools FUP normally manages itself
/// Nothing is stored until OK: Cancel throws every change away.
class ConfigDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ConfigDialog(QWidget *parent = nullptr);
    ~ConfigDialog() override;

    /// macOS notification permission, provided by the main window (the dialog does not own the
    /// notification center). Empty functions hide the section.
    struct NotificationHooks {
        /// Calls back with 0 = not asked yet, 1 = allowed, 2 = turned off, and whether macOS lets
        /// FUP play the notification sound.
        std::function<void(std::function<void(int, bool)>)> status;
        /// Shows the macOS permission prompt (only possible while it was not asked yet).
        std::function<void(std::function<void(bool)>)> request;
        /// Forgets the permission of every phone app: macOS asks again at their next notification.
        std::function<void()> resetApps;
    };
    static void setNotificationHooks(NotificationHooks hooks);
    /// Shows a sample popup with the skin of a settings value; provided by the main window.
    static void setPreviewHook(std::function<void(const QString &)> hook);
    /// "Check for updates" of FUP itself, provided by the main window.
    static void setUpdateHook(std::function<void()> hook);

    /// Development aid: writes a PNG of every page into `dir` (FUP_SKIN_SNAPSHOT_DIR, see MainWindow).
    static void snapshotPages(const QString &dir);

public slots:
    void accept() override;

protected:
    void changeEvent(QEvent *event) override;

private:
    /// A tool path with its "use my own" switch. Stored with a leading "!" while the switch is off.
    struct PathRow {
        QGroupBox *box = nullptr;
        QLineEdit *edit = nullptr;
        QString original;      ///< Stored value when the dialog opened ("!" prefix = switch off).
        QString defaultValue;  ///< Value that means "let FUP manage this tool".
    };

    QWidget *buildGeneralPage();
    QWidget *buildNotificationsPage();
    QWidget *buildWindowsPage();
    QWidget *buildAdvancedPage();
    PathRow buildPathRow(QWidget *parent, const QString &title, const QString &dialogTitle,
                         const QString &value, const QString &defaultValue);
    static QString storedPath(const PathRow &row);
    /// Wraps the page content: group boxes at the top, a stretch below.
    static QWidget *scrolledPage(QWidget *content);
    static QWidget *newPage(QVBoxLayout **layout);
    static QLabel *hint(const QString &text, QWidget *parent);

    std::function<void()> refreshNotificationStatus;
    Config *config = nullptr;
    PreferencesTabWidget *tabs = nullptr;

    // General
    QComboBox *dialogStyleCombo = nullptr;
    QCheckBox *autostartCheck = nullptr;
    QCheckBox *hiddenCheck = nullptr;
    bool autostartWas = false;
    bool hiddenWas = false;
    QCheckBox *fileMenuCheck = nullptr;
    QLabel *fileMenuStatus = nullptr;
    QPushButton *fileMenuRequest = nullptr;
    QPushButton *fileMenuOpen = nullptr;
    void refreshFileMenuStatus();
    bool fileMenuWas = false;
    QComboBox *pickerModeCombo = nullptr;
    QComboBox *singleDeviceCombo = nullptr;
    QCheckBox *wifiLinkCheck = nullptr;
    QCheckBox *updatesCheck = nullptr;
    QCheckBox *appUpdatesCheck = nullptr;
    // Notifications
    QComboBox *styleCombo = nullptr;
    QComboBox *skinCombo = nullptr;
    QComboBox *cornerCombo = nullptr;
    QComboBox *motionCombo = nullptr;
    QCheckBox *soundCheck = nullptr;
    QCheckBox *otpCheck = nullptr;
    QCheckBox *otpRulesCheck = nullptr;
    QCheckBox *listenCheck = nullptr;
    // Windows
    QCheckBox *coherenceCheck = nullptr;
    QComboBox *renderCombo = nullptr;
    QGroupBox *sizeBox = nullptr;
    QSpinBox *widthEdit = nullptr;
    QSpinBox *heightEdit = nullptr;
    // Advanced
    PathRow adbRow;
    PathRow scrcpyRow;
    PathRow serverRow;
};

#endif // CONFIGDIALOG_H
