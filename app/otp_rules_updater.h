#ifndef OTP_RULES_UPDATER_H
#define OTP_RULES_UPDATER_H

#include <QObject>
#include <QTimer>

class Config;
class QNetworkAccessManager;
class QNetworkReply;

/// Keeps the OTP detection rules current. The app always has the rules of its own build
/// (`:/otp_rules.json`). A newer rules file published as `otp_rules.json` in the GitHub releases
/// is downloaded at start-up and then daily, checked (it must compile and pass its own test cases
/// and those of this build) and cached under the application data folder. Nothing about the user
/// or their notifications is sent: it is a plain download.
class OtpRulesUpdater : public QObject
{
    Q_OBJECT
public:
    explicit OtpRulesUpdater(Config *config, QObject *parent = nullptr);

    static QString defaultUrl();
    static QString cachePath();

    /// Loads the cached rules when they are newer than the built-in ones, then checks online.
    void start();
    /// Downloads and installs a newer rules file, if there is one.
    void checkNow();

private:
    bool enabled() const;
    void finished(QNetworkReply *reply);
    /// Validates `json` against the built-in test cases and, when it is newer, installs it.
    bool install(const QByteArray &json, bool writeCache);

    Config *config;
    QNetworkAccessManager *network = nullptr;
    QTimer timer;
};

#endif // OTP_RULES_UPDATER_H
