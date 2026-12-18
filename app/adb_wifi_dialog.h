#ifndef ADB_WIFI_DIALOG_H
#define ADB_WIFI_DIALOG_H

#include <QDialog>
#include <QStringList>

class QLabel;
class QLineEdit;
class QPushButton;

/// Shown when an app is launched from a phone that is only linked over FUP Wi-Fi: mirroring and
/// launching apps need adb. Offers `adb connect` to the phone's port 5555 (and to the port the
/// phone advertises with Wireless debugging) and pairing with the code shown by Wireless debugging.
class AdbWifiDialog : public QDialog
{
    Q_OBJECT
public:
    AdbWifiDialog(const QString &adbPath, const QString &phoneAddress, const QString &deviceName,
                  QWidget *parent = nullptr);

    /// Port that `adb tcpip` opens on the phone while it is connected by USB.
    static constexpr int kTcpipPort = 5555;

private:
    /// Runs adb with `args`; `done(output)` fires on the GUI thread. Arguments are never shell-parsed.
    void runAdb(const QStringList &args, std::function<void(int, const QString &)> done);
    void connectAutomatically();
    void tryTargets(QStringList targets);
    void pairWithCode();
    void discoverServices();
    void setStatus(const QString &text, bool error = false);
    void setBusy(bool busy);

    QString adb;
    QString phone;
    QLabel *status = nullptr;
    QLineEdit *pairAddress = nullptr;
    QLineEdit *pairCode = nullptr;
    QPushButton *connectButton = nullptr;
    QPushButton *pairButton = nullptr;
    QStringList connectServices;
};

#endif // ADB_WIFI_DIALOG_H
