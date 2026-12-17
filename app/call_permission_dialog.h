#ifndef CALL_PERMISSION_DIALOG_H
#define CALL_PERMISSION_DIALOG_H

#include <QDialog>
#include <QPointer>

class Config;
class Device;
class QLabel;
class QPlainTextEdit;
class QPushButton;

/// One-time, non-modal prompt that offers to grant the call permissions over adb.
/// Only fixed constants are ever passed to adb.
class CallPermissionDialog : public QDialog
{
    Q_OBJECT
public:
    CallPermissionDialog(Device *device, Config *config, QWidget *parent = nullptr);

    /// Fixed list of runtime permissions this dialog may grant.
    static QStringList permissions();
    /// The exact commands shown to the user (same strings that are executed).
    static QStringList commandLines();
    /// True when the phone reported at least one missing call capability.
    static bool capabilitiesIncomplete(Device *device);
    /// True when the prompt was not shown yet and the user did not choose "don't ask again".
    static bool shouldPrompt(Device *device, Config *config);

signals:
    /// The grant finished; the caller should wake the phone so it sends its capabilities again.
    void granted();

private:
    void grantNext(int index, QString firstError);
    void finish(const QString &error);

    QPointer<Device> device;
    Config *config;
    QLabel *resultLabel = nullptr;
    QPushButton *grantButton = nullptr;
    QPushButton *laterButton = nullptr;
    QPushButton *neverButton = nullptr;
};

#endif // CALL_PERMISSION_DIALOG_H
