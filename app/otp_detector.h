#ifndef OTP_DETECTOR_H
#define OTP_DETECTOR_H

#include <QJsonArray>
#include <QRegularExpression>
#include <QString>
#include <QStringList>

enum class OtpConfidence { Low, Medium, High, Multiple };

struct OtpResult {
    OtpConfidence confidence = OtpConfidence::Low;
    QString code;
};

/// Detection rules: the regular expressions, numeric limits and the confidence levels that copy
/// automatically. They live in `otp_rules.json`: a copy is compiled into the app and a newer
/// one can be downloaded from the GitHub releases (see OtpRulesUpdater).
struct OtpRules {
    int version = 0;
    QRegularExpression numeric;
    QRegularExpression alphanumeric;
    QRegularExpression credentialCue;
    QRegularExpression specificCue;
    QRegularExpression negativeCue;
    QRegularExpression dateLike;
    int minDigits = 4;
    int maxDigits = 8;
    int minAlnum = 4;
    int maxAlnum = 12;
    int cueDistance = 40;
    int adjacentCredentialDistance = 25;
    bool autoCopyMedium = false;
    QJsonArray tests;

    /// Parses and validates a rules file (size, schema, every regex compiles, sane limits).
    static bool parse(const QByteArray &json, OtpRules *out, QString *error = nullptr);
    /// True when every case of `cases` (and of `tests`) gives the expected automatic copy.
    bool passes(const QJsonArray &cases, QString *failure = nullptr) const;
    bool copies(OtpConfidence confidence) const;
};

class OtpDetector
{
public:
    /// Detects with the active rules (the compiled-in ones until another set is installed).
    static OtpResult detect(const QString &title, const QString &body);
    static OtpResult detect(const OtpRules &rules, const QString &title, const QString &body);

    /// Whether a detection of this confidence is copied to the clipboard without asking.
    static bool shouldAutoCopy(OtpConfidence confidence);

    static const OtpRules &activeRules();
    /// Replaces the active rules. GUI thread only.
    static void setActiveRules(const OtpRules &rules);
    /// The rules compiled into this build (from `:/otp_rules.json`).
    static const OtpRules &bundledRules();
};

#endif
