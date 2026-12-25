#ifndef DEVICE_CENTER_H
#define DEVICE_CENTER_H

#include "device_card_widget.h"

#include <QHash>
#include <QList>
#include <QPointer>
#include <QWidget>

class Config;
class DeviceProfiles;
class DeviceSettingsPanel;
class DeviceFadeIn;
class FupButton;
class FupField;
class FupLabel;
class FupBadge;
class DeviceIconTile;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QSplitter;
class QStackedWidget;
class QTimer;

/// Control center: one card per known device (connected or not) and a detail panel with the
/// name, icon and actions of the selected one. It never talks to adb: the integration pushes
/// state in with setDevices() / updateDevice() and connects the request signals.
class DeviceCenter : public QWidget
{
    Q_OBJECT
public:
    /// `profiles` and `config` are not owned and must outlive the window. Without a `config` the
    /// per-device settings tabs are not built (only the General page).
    explicit DeviceCenter(DeviceProfiles *profiles, Config *config = nullptr, QWidget *parent = nullptr);

    /// Replaces everything shown. Known devices missing from the list are shown offline from
    /// their stored history.
    void setDevices(const QList<DeviceInfoSnapshot> &devices);
    /// Adds or refreshes one device.
    void updateDevice(const DeviceInfoSnapshot &snapshot);
    /// Selects a device if it is known.
    void selectDevice(const QString &id);
    QString currentDeviceId() const;
    /// Footer message ("Reconnecting to %1..."); empty clears it.
    void setStatusMessage(const QString &message);
    /// While true the action buttons are disabled (long launcher batches).
    void setBusy(bool busy);

signals:
    void reconnectRequested(const QString &id);
    void pairRequested(const QString &id);
    /// "Link adb over Wi-Fi": opens the adb Wi-Fi linker for a phone that has no adb.
    void adbWifiRequested(const QString &id);
    void unpairRequested(const QString &id);
    void openHomeRequested(const QString &id);
    void addHomeLauncherRequested(const QString &id);
    void removeHomeLauncherRequested(const QString &id);
    void configureHomeRequested(const QString &id);
    /// The Home settings of the Apps tab were saved: the open Launchpad of the device reloads them.
    void homeSettingsApplied(const QString &id);
    void addAllLaunchersRequested(const QString &id);
    void removeAllLaunchersRequested(const QString &id);
    /// Emitted only after the user confirmed. DeviceProfiles::forget() is already done.
    void forgetRequested(const QString &id);
    /// "Configure phone..." in the empty state.
    void setupRequested();

protected:
    void resizeEvent(QResizeEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void rebuild();
    void sortSnapshots();
    DeviceInfoSnapshot snapshotFor(const QString &id) const;
    QListWidgetItem *itemFor(const QString &id) const;
    void refreshRow(QListWidgetItem *item);
    void refreshDetail();
    void onCurrentChanged();
    void commitName();
    void resetName();
    void chooseIcon();
    void confirmForget();
    void onProfileChanged(const QString &id);
    void updateOrientation();
    void saveGeometrySetting();

    void refreshIcons();
    void copyIdentifier();

    DeviceProfiles *profiles;
    Config *config;
    DeviceSettingsPanel *settings = nullptr;
    QString settingsDevice; ///< device the settings tabs currently show
    QList<DeviceInfoSnapshot> snapshots;
    QString currentId;
    QString boundId; ///< device the name field currently edits
    QString shownId; ///< device the detail panel last animated in
    bool busy = false;

    QStackedWidget *stack;
    QSplitter *splitter;
    QWidget *sidePane;
    QListWidget *list;
    QWidget *detail;
    QWidget *detailContent;
    DeviceIconTile *iconTile;
    FupLabel *titleLabel;
    FupBadge *stateBadge;
    FupBadge *transportBadge;
    FupButton *changeIconButton;
    FupField *nameField;
    QLineEdit *nameEdit;
    FupButton *resetNameButton;
    FupLabel *connValue, *pairValue, *appValue, *seenValue, *idValue;
    FupButton *copyIdButton;
    QTimer *copyTimer;
    FupButton *adbWifiButton = nullptr;
    FupButton *reconnectButton, *pairButton, *openHomeButton, *homeLauncherButton, *configureHomeButton,
        *addAllButton, *removeAllButton, *forgetButton;
    QWidget *homeGroup;
    QWidget *appsGroup;
    QWidget *statusStrip;
    FupLabel *statusLabel;
    QWidget *emptyPage;
    FupButton *setupButton;
    DeviceFadeIn *detailFade;
    DeviceFadeIn *emptyFade;
};

#endif // DEVICE_CENTER_H
