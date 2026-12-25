#ifndef LAUNCHPAD_SETTINGS_DIALOG_H
#define LAUNCHPAD_SETTINGS_DIALOG_H

#include "launchpad_settings.h"

#include <QDialog>
#include <QList>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QRadioButton;
class QSlider;
class LaunchpadStylePreview;

/// The controls of the per-device launchpad settings: view style (with a small preview), icon size,
/// labels, sort, close on open, clearing pinned apps and recents, and the desktop launcher button.
/// Embedded in the device settings (Apps tab) it saves every change at once (setAutoApply); inside
/// LaunchpadSettingsDialog the values are written on OK (apply()).
class LaunchpadSettingsPanel : public QWidget
{
    Q_OBJECT
public:
    explicit LaunchpadSettingsPanel(const QString &deviceId, QWidget *parent = nullptr);

    /// Loads another device (no-op for the one already shown: a refresh must not fight an edit).
    void setDevice(const QString &deviceId);
    /// Re-reads only what other windows change (pinned and recent apps) for the clear buttons.
    void refreshClearButtons();
    /// Save every change as soon as it is made.
    void setAutoApply(bool on) { m_autoApply = on; }
    /// Launcher section: hidden unless `supported`; the button reads Add or Remove by `exists`.
    void setHomeLauncherState(bool supported, bool exists);
    /// Writes the values to the settings file and emits settingsApplied().
    void apply();

signals:
    /// The user pressed the launcher button; the host adds or removes it, then calls
    /// setHomeLauncherState() again.
    void homeLauncherRequested(const QString &deviceId);
    /// The values were saved; the window of this device should reload them.
    void settingsApplied(const QString &deviceId);

private:
    void build();
    void updatePreview();
    void edited();

    QString m_deviceId;
    LaunchpadSettings m_settings;
    QList<QRadioButton *> m_styleButtons;
    LaunchpadStylePreview *m_preview = nullptr;
    QSlider *m_iconSize = nullptr;
    QLabel *m_iconSizeValue = nullptr;
    QCheckBox *m_showLabels = nullptr;
    QComboBox *m_sort = nullptr;
    QCheckBox *m_closeOnOpen = nullptr;
    QPushButton *m_clearPinned = nullptr;
    QPushButton *m_clearRecents = nullptr;
    QWidget *m_launcherRow = nullptr;
    QPushButton *m_launcherButton = nullptr;
    bool m_pinnedCleared = false;
    bool m_recentsCleared = false;
    bool m_loading = false;
    bool m_autoApply = false;
};

/// Dialog around LaunchpadSettingsPanel with OK and Cancel; the Launchpad opens it on its own.
class LaunchpadSettingsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit LaunchpadSettingsDialog(const QString &deviceId, QWidget *parent = nullptr);

    /// Launcher section: hidden unless `supported`; the button reads Add or Remove by `exists`.
    void setHomeLauncherState(bool supported, bool exists);

signals:
    void homeLauncherRequested(const QString &deviceId);
    void settingsApplied(const QString &deviceId);

public slots:
    /// Writes the values to the settings file and emits settingsApplied().
    void accept() override;

private:
    LaunchpadSettingsPanel *m_panel = nullptr;
};

#endif // LAUNCHPAD_SETTINGS_DIALOG_H
