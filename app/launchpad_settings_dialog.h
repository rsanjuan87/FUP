#ifndef LAUNCHPAD_SETTINGS_DIALOG_H
#define LAUNCHPAD_SETTINGS_DIALOG_H

#include "launchpad_settings.h"

#include <QDialog>
#include <QList>

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QRadioButton;
class QSlider;
class LaunchpadStylePreview;

/// Per-device settings of the launchpad: view style (with a small preview), icon size, labels,
/// sort, close on open, and clearing pinned apps and recents. Changes are written on OK.
class LaunchpadSettingsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit LaunchpadSettingsDialog(const QString &deviceId, QWidget *parent = nullptr);

    /// Launcher section: hidden unless `supported`; the button reads Add or Remove by `exists`.
    void setHomeLauncherState(bool supported, bool exists);

signals:
    /// The user pressed the launcher button; the host adds or removes it, then calls
    /// setHomeLauncherState() again.
    void homeLauncherRequested(const QString &deviceId);
    /// The values were saved; the window of this device should reload them.
    void settingsApplied(const QString &deviceId);

public slots:
    /// Writes the values to the settings file and emits settingsApplied().
    void accept() override;

private:
    void updatePreview();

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
};

#endif // LAUNCHPAD_SETTINGS_DIALOG_H
