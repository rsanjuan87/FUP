#ifndef CONFIGDIALOG_H
#define CONFIGDIALOG_H

#include "config.h"

#include <QDialog>
#include <functional>

namespace Ui {
class ConfigDialog;
}

class QCheckBox;
class QComboBox;

class ConfigDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ConfigDialog(QWidget *parent = nullptr);
    ~ConfigDialog();

    /// macOS notification permission, provided by the main window (the dialog does not own the
    /// notification center). Empty functions hide the section.
    struct NotificationHooks {
        /// Calls back with 0 = not asked yet, 1 = allowed, 2 = turned off.
        std::function<void(std::function<void(int)>)> status;
        /// Shows the macOS permission prompt (only possible while it was not asked yet).
        std::function<void(std::function<void(bool)>)> request;
        /// Forgets the permission of every phone app: macOS asks again at their next notification.
        std::function<void()> resetApps;
    };
    static void setNotificationHooks(NotificationHooks hooks);

public slots:
    void accept();
    void editAdbPath();
    void editScrcpyPath();
    void editScrcpyServerPath();
    void toggleCustomAdbPath(bool v);
    void toggleCustomScrcpyPath(bool v);
    void toggleCustomScrcpyServerPath(bool v);
    void setAdbPath(QString v);
    void setScrcpyPath(QString v);
    void setScrcpyServerPath(QString v);
    void setCoherenceMode(bool v);

private slots:
    void on_customScreenSizeCheck_toggled(bool checked);

    void on_widthEdit_valueChanged(int);

    void on_heightEdit_valueChanged(int);

protected:
    void changeEvent(QEvent *event) override;

private:
    std::function<void()> refreshNotificationStatus;
    Ui::ConfigDialog *ui;
    Config* config;
    QComboBox *styleCombo = nullptr;
    QComboBox *cornerCombo = nullptr;
    QComboBox *motionCombo = nullptr;
    QCheckBox *listenCheck = nullptr;
    QCheckBox *otpCheck = nullptr;
    QCheckBox *otpRulesCheck = nullptr;
    QCheckBox *wifiLinkCheck = nullptr;
    QCheckBox *updatesCheck = nullptr;
    void buildPopupSettings();
    void buildToolsSettings();
};

#endif // CONFIGDIALOG_H
