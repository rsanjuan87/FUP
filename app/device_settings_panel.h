#ifndef DEVICE_SETTINGS_PANEL_H
#define DEVICE_SETTINGS_PANEL_H

#include <functional>
#include <QString>
#include "preferences_tabs.h"

class Config;
class QCheckBox;
class QComboBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QListWidget;
class LaunchpadSettingsPanel;
class QPushButton;
class QSpinBox;

/// Per-device settings dialog: Apps, Notifications and calls, Display and audio, and Device.
/// The Device tab contains the page supplied by the host plus advanced options. Every change is
/// written to Config at once (no OK button); inherited overrides are removed from the file.
/// Nothing here talks to adb: actions leave as signals.
class DeviceSettingsPanel : public PreferencesTabWidget
{
    Q_OBJECT
public:
    /// `config` is not owned and must outlive the panel.
    explicit DeviceSettingsPanel(Config *config, QWidget *parent = nullptr);

    /// Adds the host's device identity/actions page to the Device tab. The panel takes ownership.
    void setGeneralPage(QWidget *page);
    /// Shows the settings of a device; an empty id disables the panel.
    void setDevice(const QString &id, bool connected);
    /// Re-reads every value of the current device (after the global settings changed).
    void reload();
    /// Selects one of the grouped settings tabs by a stable page name.
    void showPage(const QString &name);
    /// Removes a tab and returns its widget with no parent, so another window can host it.
    /// Index order: apps, alerts, display/audio, device.
    QWidget *takePage(int index);

public:
    struct AppEntry { QString pkgId; QString label; };
    /// Apps of a device (id) that the notification list shows; set once by the main window.
    static void setAppProvider(std::function<QList<AppEntry>(const QString &deviceId)> provider);

    /// Launcher section of the Home settings: hidden unless `supported`, Add or Remove by `exists`.
    void setHomeLauncherState(bool supported, bool exists);

signals:
    void configureHomeRequested(const QString &id);
    /// The Home settings of the Apps tab were saved (the open Launchpad of the device reloads them).
    void homeSettingsApplied(const QString &id);
    /// The desktop launcher button of the Home settings: add or remove it.
    void homeLauncherRequested(const QString &id);
    void reconnectRequested(const QString &id);
    /// The "Forget device..." button; the center asks for confirmation.
    void forgetClicked(const QString &id);
    /// Something stored for the device changed (id, setting name).
    void settingChanged(const QString &id, const QString &name);

private:
    struct SizeRow {
        QString pkgKey;            ///< "" (device), Defs::ActionMainScreen, Defs::ActionVirtualDesktop
        QString dpiName;           ///< "default", "main", "desktop"
        QCheckBox *custom = nullptr;
        QLineEdit *size = nullptr;
        QSpinBox *dpi = nullptr;
    };

    QWidget *buildDisplayPage();
    QWidget *buildAudioPage();
    QWidget *buildAlertsPage();
    void refreshNotifApps();
    QWidget *buildHomePage();
    QWidget *buildDevicePage();
    QWidget *buildAdvancedPage();
    QComboBox *overrideCombo(const QList<QPair<QString, QString>> &choices, QWidget *parent);
    void setCombo(QComboBox *combo, const QString &value);
    void bindOverrideCombo(QComboBox *combo, const QString &name);
    void commitSizeRow(int index);
    void refreshAppSizes();
    void addAppSize();
    void removeAppSize();
    void refreshHome();
    void resetDevice();
    void changed(const QString &name);

    Config *config;
    QString id;
    bool loading = false;
    QWidget *generalHolder = nullptr;

    QList<SizeRow> rows;
    QComboBox *renderCombo, *codecCombo, *flexCombo, *audioCombo, *desktopCombo = nullptr;
    QComboBox *coherenceCombo = nullptr;
    QLabel *coherenceHint = nullptr;
    QListWidget *appSizes;
    QLineEdit *appPkg, *appSize;
    QPushButton *appAdd, *appRemove;
    QLabel *sizeError, *audioHint;
    LaunchpadSettingsPanel *homePanel = nullptr;
    QCheckBox *notifCheck, *callsCheck, *reconnectCheck;
    QComboBox *otpCombo = nullptr;
    QLineEdit *notifAppFilter = nullptr;
    QPushButton *notifToggleAll = nullptr;
    bool notifAllChecked() const;
    void updateNotifToggleAll();
    QListWidget *notifApps = nullptr;
    QGroupBox *notifAppsBox = nullptr;
    QPushButton *reconnectNow, *resetButton, *forgetButton;
};

#endif // DEVICE_SETTINGS_PANEL_H
