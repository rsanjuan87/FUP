#ifndef ADB_WIFI_DIALOG_H
#define ADB_WIFI_DIALOG_H

#include <QDialog>
#include <QStringList>

class QLabel;
class QLineEdit;
class QPushButton;
class QTimer;

/// Shown when an app is launched from a phone that is only linked over FUP Wi-Fi: mirroring and
/// launching apps need adb. Offers `adb connect` to the phone's port 5555 (and to the port the
/// phone advertises with Wireless debugging), pairing with the code shown by Wireless debugging and
/// pairing by scanning a QR code (`WIFI:T:ADB;S:<name>;P:<password>;;`) with the phone.
class AdbWifiDialog : public QDialog
{
    Q_OBJECT
public:
    AdbWifiDialog(const QString &adbPath, const QString &phoneAddress, const QString &deviceName,
                  QWidget *parent = nullptr, int preferredPort = 0);

    /// Port that `adb tcpip` opens on the phone while it is connected by USB.
    static constexpr int kTcpipPort = 5555;

    /// "ip:port" of the last successful `adb connect` (empty if none).
    QString connectedTarget() const { return lastTarget; }

private:
    /// Runs adb with `args`; `done(output)` fires on the GUI thread. Arguments are never shell-parsed.
    void runAdb(const QStringList &args, std::function<void(int, const QString &)> done);
    void connectAutomatically();
    void tryTargets(QStringList targets);
    void pairWithCode();
    void discoverServices();
    void startQrPairing();
    void pollQrService();
    void pairThenConnect(const QString &endpoint, const QString &secret, bool fromQr);
    void awaitConnection(const QString &host, const QStringList &before, int attemptsLeft);
    void setStatus(const QString &text, bool error = false);
    void setBusy(bool busy);

    QString adb;
    QString phone;
    QString lastTarget;
    QLabel *status = nullptr;
    QLineEdit *pairAddress = nullptr;
    QLineEdit *pairCode = nullptr;
    QPushButton *connectButton = nullptr;
    QPushButton *pairButton = nullptr;
    QStringList connectServices;
    int preferredPort = 0;
    QLabel *qrLabel = nullptr;
    QTimer *qrTimer = nullptr;
    QString qrName;
    QString qrPassword;
    bool qrPairing = false;
};

#endif // ADB_WIFI_DIALOG_H
